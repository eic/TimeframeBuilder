#!/bin/bash
#
# Check that timeframe_builder accepts the sources in a configuration file as a
# list or as a dictionary, and that it rejects duplicate source names, also when
# they come from input files on the command line.
#
# Usage: test_source_names.sh [path/to/timeframe_builder]

BIN=${1:-./install/bin/timeframe_builder}
WORKDIR=$(mktemp -d)
trap 'rm -rf "$WORKDIR"' EXIT
CONFIG=$WORKDIR/config.yml

nfail=0

# report DESCRIPTION EXPECTED GOT
report() {
  if [ "$2" == "$3" ]; then
    echo "ok:   $1"
  else
    printf 'FAIL: %s\n--- expected:\n%s\n--- got:\n%s\n' "$1" "$2" "$3"
    nfail=$((nfail + 1))
  fi
}

# Print the parsed configuration for the config file on stdin. The run itself
# fails later on, since the input files do not exist.
parsed() {
  cat > "$CONFIG"
  "$BIN" --config "$CONFIG" --output "$WORKDIR/out.edm4hep.root" "$@" 2>&1 |
    sed -n '/^=== Timeframe Merger Configuration/,/^=====*$/p'
}

# expect_error DESCRIPTION MESSAGE ARGS..., with the config file on stdin
expect_error() {
  local description=$1 message=$2 output status
  shift 2
  cat > "$CONFIG"
  output=$("$BIN" --config "$CONFIG" --output "$WORKDIR/out.edm4hep.root" "$@" \
    2>&1)
  status=$?
  report "$description" "status 1, Error: $message" \
    "status $status, $(printf '%s\n' "$output" | tail -n 1)"
}

duplicate() {
  echo "duplicate source name '$1' in $CONFIG: source names must be unique" \
    "(a source without 'name' is called 'signal')"
}

LIST="
sources:
  - input_files: [missing_s.edm4hep.root]
    name: signal
    static_number_of_events: true
  - name: background
    input_files: [missing_b1.edm4hep.root, missing_b2.edm4hep.root]
    mean_event_frequency: 0.25
    generator_status_offset: 1000
"
DICTIONARY="
sources:
  signal:
    input_files: [missing_s.edm4hep.root]
    static_number_of_events: true
  background:
    name: background
    input_files: [missing_b1.edm4hep.root, missing_b2.edm4hep.root]
    mean_event_frequency: 0.25
    generator_status_offset: 1000
"

list=$(parsed <<< "$LIST")
report "list of sources, in file order" $'  Name: signal\n  Name: background' \
  "$(grep '^  Name:' <<< "$list")"
report "dictionary equivalent to list" "$list" "$(parsed <<< "$DICTIONARY")"

OVERRIDE=(--source:background:input_files missing_cli.edm4hep.root
  --source:background:frequency 0.5)
list=$(parsed "${OVERRIDE[@]}" <<< "$LIST")
report "command-line override by name" \
  "Source 1 input files: missing_cli.edm4hep.root " \
  "$(grep '^Source 1' <<< "$list")"
report "same override for dictionary and list" "$list" \
  "$(parsed "${OVERRIDE[@]}" <<< "$DICTIONARY")"

report "dictionary source with files from the command line only" \
  "  Name: background" \
  "$(parsed "${OVERRIDE[@]}" <<< $'sources:\n  background:' | grep '^  Name:')"

report "single unnamed source in list" "  Name: signal" \
  "$(parsed <<< 'sources: [{input_files: [missing.edm4hep.root]}]' |
    grep '^  Name:')"

expect_error "duplicate name in list" "$(duplicate background)" << 'EOF'
sources:
  - {name: signal, input_files: [missing_s.edm4hep.root]}
  - {name: background, input_files: [missing_b1.edm4hep.root]}
  - {name: background, input_files: [missing_b2.edm4hep.root]}
EOF

expect_error "duplicate name in list, without input files" \
  "$(duplicate background)" << 'EOF'
sources: [{name: background}, {name: background}]
EOF

expect_error "unnamed source next to signal" "$(duplicate signal)" << 'EOF'
sources:
  - {name: signal, input_files: [missing_s.edm4hep.root]}
  - {input_files: [missing_b.edm4hep.root]}
EOF

expect_error "name different from dictionary key" \
  "source 'signal' in $CONFIG has a different 'name': 'background'" << 'EOF'
sources:
  signal: {name: background, input_files: [missing_s.edm4hep.root]}
EOF

expect_error "settings of one source instead of a dictionary of sources" \
  "source 'name' in $CONFIG must be a dictionary of settings" << 'EOF'
sources:
  name: signal
  input_files: [missing_s.edm4hep.root]
EOF

expect_error "scalar sources" \
  "'sources' in $CONFIG must be a list or a dictionary of sources" << 'EOF'
sources: missing_s.edm4hep.root
EOF

# Input files without --source:NAME:input_files form a source named 'signal'
POSITIONAL="duplicate source name 'signal': input files without \
--source:NAME:input_files form a source named 'signal', which is already defined"
expect_error "positional input file next to signal in list" "$POSITIONAL" \
  extra.edm4hep.root <<< "$LIST"
expect_error "positional input file next to signal in dictionary" \
  "$POSITIONAL" extra.edm4hep.root <<< "$DICTIONARY"
expect_error "positional input file next to signal without input files" \
  "$POSITIONAL" extra.edm4hep.root <<< 'sources: [{name: signal}]'
expect_error "positional input file next to --source:signal" "$POSITIONAL" \
  --source:signal:frequency 0.5 extra.edm4hep.root <<< ''

BACKGROUND='sources: [{name: background, input_files: [missing_b.edm4hep.root]}]'
report "positional input file next to background" \
  $'  Name: background\n  Name: signal' \
  "$(parsed extra.edm4hep.root <<< "$BACKGROUND" | grep '^  Name:')"
report "positional input file only" "  Name: signal" \
  "$(parsed extra.edm4hep.root <<< '' | grep '^  Name:')"

# yaml-cpp itself may reject repeated keys, so do not check the message
cat > "$CONFIG" << 'EOF'
sources:
  background: {input_files: [missing_b1.edm4hep.root]}
  background: {input_files: [missing_b2.edm4hep.root]}
EOF
report "duplicate key in dictionary" "" "$("$BIN" --config "$CONFIG" \
  --output "$WORKDIR/out.edm4hep.root" 2>&1 | grep '^=== Timeframe')"

echo "$nfail failed"
[ "$nfail" -eq 0 ]
