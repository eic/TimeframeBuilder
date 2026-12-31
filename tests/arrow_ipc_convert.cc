// Converts between podio ROOT files and Arrow IPC streams with one timeframe or
// event per record batch. It only uses podio and Arrow, not the code of
// timeframe_builder, so that the tests can use it to check the Arrow backends.
//
// Usage: arrow_ipc_convert INPUT.root OUTPUT.arrow
//        arrow_ipc_convert INPUT.arrow OUTPUT.root
#include <arrow/io/file.h>
#include <arrow/ipc/reader.h>
#include <arrow/ipc/writer.h>
#include <arrow/record_batch.h>
#include <arrow/result.h>
#include <arrow/table.h>
#include <iostream>
#include <podio/Frame.h>
#include <podio/ROOTReader.h>
#include <podio/ROOTWriter.h>
#include <podio/utilities/ArrowFrameConverter.h>
#include <stdexcept>
#include <string>

namespace {

void check(const arrow::Status &status) {
  if (!status.ok()) {
    throw std::runtime_error(status.ToString());
  }
}

template <typename T> T check(arrow::Result<T> result) {
  check(result.status());
  return std::move(result).ValueOrDie();
}

std::size_t rootToArrow(const std::string &input, const std::string &output) {
  podio::ROOTReader reader;
  reader.openFile(input);
  auto stream = check(arrow::io::FileOutputStream::Open(output));
  std::shared_ptr<arrow::ipc::RecordBatchWriter> writer;

  const std::size_t entries = reader.getEntries("events");
  for (std::size_t i = 0; i < entries; ++i) {
    const podio::Frame frame(reader.readEntry("events", i));
    const auto table =
        podio::convertFrameToTable(frame, frame.getAvailableCollections());
    const auto batch = check(table->CombineChunksToBatch());
    if (!writer) {
      writer = check(arrow::ipc::MakeStreamWriter(stream, batch->schema()));
    }
    check(writer->WriteRecordBatch(*batch));
  }
  if (writer) {
    check(writer->Close());
  }
  check(stream->Close());
  return entries;
}

std::size_t arrowToRoot(const std::string &input, const std::string &output) {
  auto stream = check(arrow::io::ReadableFile::Open(input));
  auto reader = check(arrow::ipc::RecordBatchStreamReader::Open(stream));
  podio::ROOTWriter writer(output);

  std::size_t entries = 0;
  while (const auto batch = check(reader->Next())) {
    const auto table = check(arrow::Table::FromRecordBatches({batch}));
    writer.writeFrame(podio::convertTableToFrame(table), "events");
    ++entries;
  }
  writer.finish();
  return entries;
}

} // namespace

int main(int argc, char *argv[]) {
  if (argc != 3) {
    std::cerr << "Usage: " << argv[0] << " INPUT OUTPUT (.root and .arrow)"
              << std::endl;
    return 2;
  }
  try {
    const std::string input = argv[1];
    const std::string output = argv[2];
    const std::size_t entries = input.ends_with(".arrow")
                                    ? arrowToRoot(input, output)
                                    : rootToArrow(input, output);
    std::cout << "Converted " << entries << " entries from " << input << " to "
              << output << std::endl;
    if (entries == 0) {
      throw std::runtime_error("no entries in " + input);
    }
    return 0;
  } catch (const std::exception &e) {
    std::cerr << "Error: " << e.what() << std::endl;
    return 1;
  }
}
