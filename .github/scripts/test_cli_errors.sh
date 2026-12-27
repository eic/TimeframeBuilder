#!/bin/bash
#
# Check that timeframe_builder reports invalid command-line and configuration
# values with a message that names the option, the value and what was expected,
# and that it exits with a non-zero status.
#
# Usage: test_cli_errors.sh [path/to/timeframe_builder]

BIN=${1:-./install/bin/timeframe_builder}
WORKDIR=$(mktemp -d)
trap 'rm -rf "$WORKDIR"' EXIT

npass=0
nfail=0

# expect_error DESCRIPTION EXPECTED_MESSAGE ARGS...
# The run must fail, and its last line of output must be exactly
# "Error: EXPECTED_MESSAGE".
expect_error() {
  local description=$1 expected="Error: $2" output status last
  shift 2
  output=$("$BIN" "$@" 2>&1)
  status=$?
  last=$(printf '%s\n' "$output" | tail -n 1)
  if [ "$status" -eq 0 ]; then
    echo "FAIL: $description: exit status 0, expected failure"
    nfail=$((nfail + 1))
  elif [ "$status" -gt 1 ]; then
    echo "FAIL: $description: exit status $status, expected 1"
    printf '%s\n' "$output" | tail -n 5
    nfail=$((nfail + 1))
  elif [ "$last" != "$expected" ]; then
    echo "FAIL: $description"
    echo "  expected: $expected"
    echo "  got:      $last"
    nfail=$((nfail + 1))
  else
    echo "ok:   $description"
    npass=$((npass + 1))
  fi
}

# expect_accepted DESCRIPTION EXPECTED_CONFIG_LINE ARGS...
# The arguments must pass the parser: the printed configuration must contain
# the expected line. The run itself still fails, since the input file does not
# exist, but not with an "invalid value" error.
expect_accepted() {
  local description=$1 expected=$2 output
  shift 2
  output=$("$BIN" "$@" 2>&1)
  if ! printf '%s\n' "$output" | grep -qxF -- "$expected"; then
    echo "FAIL: $description: configuration line not found: '$expected'"
    printf '%s\n' "$output" | tail -n 5
    nfail=$((nfail + 1))
  elif printf '%s\n' "$output" | grep -q "invalid value\|missing value"; then
    echo "FAIL: $description: unexpected parse error"
    nfail=$((nfail + 1))
  else
    echo "ok:   $description"
    npass=$((npass + 1))
  fi
}

IN="--source:bg1:input_files $WORKDIR/does_not_exist.edm4hep.root"
OUT="--output $WORKDIR/out.edm4hep.root"

# --- per-source options -------------------------------------------------------

# The case that prompted these checks: a shell script passed an empty frequency
expect_error "empty source frequency" \
  "invalid value '' for --source:bg1:frequency: expected a non-negative number (value is empty)" \
  --random-seed 1 --nevents 5 --duration 2000 $OUT $IN \
  --source:bg1:frequency "" --source:bg1:skip 0 \
  --source:bg1:status_offset "" --source:bg1:repeat_on_eof true

expect_error "non-numeric source frequency" \
  "invalid value 'abc' for --source:bg1:frequency: expected a non-negative number (not a number)" \
  $IN --source:bg1:frequency abc

expect_error "trailing characters in source frequency" \
  "invalid value '12abc' for --source:bg1:frequency: expected a non-negative number (unexpected characters 'abc' after the number)" \
  $IN --source:bg1:frequency 12abc

expect_error "out-of-range source frequency" \
  "invalid value '1e999' for --source:bg1:frequency: expected a non-negative number (value is out of range)" \
  $IN --source:bg1:frequency 1e999

expect_error "negative source frequency" \
  "invalid value '-0.5' for --source:bg1:frequency: expected a non-negative number (value is negative)" \
  $IN --source:bg1:frequency -0.5

expect_error "non-finite source frequency" \
  "invalid value 'nan' for --source:bg1:frequency: expected a non-negative number (value is not finite)" \
  $IN --source:bg1:frequency nan

expect_error "empty source status offset" \
  "invalid value '' for --source:bg1:status_offset: expected an integer (value is empty)" \
  $IN --source:bg1:status_offset ""

expect_error "non-integer source status offset" \
  "invalid value '1.5' for --source:bg1:status_offset: expected an integer (unexpected characters '.5' after the number)" \
  $IN --source:bg1:status_offset 1.5

expect_error "out-of-range source status offset" \
  "invalid value '99999999999' for --source:bg1:status_offset: expected an integer (value is out of range)" \
  $IN --source:bg1:status_offset 99999999999

expect_error "negative source events per frame" \
  "invalid value '-1' for --source:bg1:events_per_frame: expected a non-negative integer (value is negative)" \
  $IN --source:bg1:events_per_frame -1

expect_error "negative source skip" \
  "invalid value '-3' for --source:bg1:skip: expected a non-negative integer (value is negative)" \
  $IN --source:bg1:skip -3

expect_error "invalid source boolean" \
  "invalid value 'maybe' for --source:bg1:repeat_on_eof: expected true or false (or 1/0, yes/no, on/off)" \
  $IN --source:bg1:repeat_on_eof maybe

expect_error "empty source boolean" \
  "invalid value '' for --source:bg1:static_events: expected true or false (or 1/0, yes/no, on/off) (value is empty)" \
  $IN --source:bg1:static_events ""

expect_error "missing source value at end of arguments" \
  "missing value for --source:bg1:frequency" \
  $IN --source:bg1:frequency

expect_error "missing source value before another option" \
  "missing value for --source:bg1:frequency (it is followed by '--source:bg1:skip')" \
  $IN --source:bg1:frequency --source:bg1:skip 0

expect_error "unknown source property" \
  "unknown source property 'freq' in option '--source:bg1:freq': valid properties are input_files, skip, frequency, static_events, events_per_frame, bunch_crossing, beam_attachment, beam_angle, beam_speed, beam_spread, status_offset, keep_weight, already_merged, tree_name, repeat_on_eof" \
  $IN --source:bg1:freq 1.0

expect_error "missing source name" \
  "missing source name in option '--source::frequency': expected --source:NAME:PROPERTY VALUE" \
  --source::frequency 1.0

# --- general and default-source options ---------------------------------------

expect_error "empty --nevents" \
  "invalid value '' for -n/--nevents: expected a non-negative integer (value is empty)" \
  $IN --nevents ""

expect_error "non-integer -n" \
  "invalid value '5x' for -n/--nevents: expected a non-negative integer (unexpected characters 'x' after the number)" \
  $IN -n 5x

expect_error "negative --nevents" \
  "invalid value '-5' for -n/--nevents: expected a non-negative integer (value is negative)" \
  $IN --nevents -5

expect_error "non-numeric --duration" \
  "invalid value 'long' for -d/--duration: expected a positive number (not a number)" \
  $IN --duration long

expect_error "negative --duration" \
  "invalid value '-2000' for -d/--duration: expected a positive number (value is negative)" \
  $IN --duration -2000

expect_error "zero --bunch-period" \
  "invalid value '0' for -p/--bunch-period: expected a positive number (value is zero)" \
  $IN --bunch-period 0

expect_error "negative default-source --frequency" \
  "invalid value '-1' for -f/--frequency: expected a non-negative number (value is negative)" \
  $IN --frequency -1

expect_error "out-of-range --random-seed" \
  "invalid value '99999999999' for --random-seed: expected a non-negative integer (value is out of range)" \
  $IN --random-seed 99999999999

expect_error "non-integer --status-offset" \
  "invalid value 'x' for --status-offset: expected an integer (not an integer)" \
  $IN --status-offset x

expect_error "invalid --keep-weight" \
  "invalid value '2' for --keep-weight: expected true or false (or 1/0, yes/no, on/off)" \
  $IN --keep-weight 2

expect_error "missing value for --duration" \
  "missing value for -d/--duration (use --help for usage)" \
  $IN --duration

expect_error "unknown option" \
  "unknown or ambiguous option, or unexpected value for an option without one: '--no-such-option' (use --help for usage)" \
  $IN --no-such-option

expect_error "duration shorter than bunch period" \
  "Invalid bunch structure configuration: timeframe duration (5.000000 ns) must be at least the bunch crossing period (10.152000 ns)" \
  $IN --duration 5

# --- YAML configuration -------------------------------------------------------

CFG=$WORKDIR/config.yml

cat > "$CFG" <<YAML
max_events: 5
sources:
  - name: signal
    mean_event_frequency: 1.0
  - name: bg1
    mean_event_frequency: fast
YAML
expect_error "non-numeric YAML source frequency" \
  "invalid value 'fast' for 'mean_event_frequency' of source 'bg1' in $CFG line 6: expected a non-negative number" \
  --config "$CFG"

cat > "$CFG" <<YAML
sources:
  - name: bg1
    mean_event_frequency:
YAML
expect_error "empty YAML source frequency" \
  "invalid value '' for 'mean_event_frequency' of source 'bg1' in $CFG: expected a non-negative number (value is empty)" \
  --config "$CFG"

cat > "$CFG" <<YAML
sources:
  - name: bg1
    mean_event_frequency: -2.5
YAML
expect_error "negative YAML source frequency" \
  "invalid value '-2.5' for 'mean_event_frequency' of source 'bg1' in $CFG line 3: expected a non-negative number (value is negative)" \
  --config "$CFG"

cat > "$CFG" <<YAML
sources:
  - repeat_on_eof: maybe
YAML
expect_error "invalid YAML boolean in unnamed source" \
  "invalid value 'maybe' for 'repeat_on_eof' of source #1 in $CFG line 2: expected true or false" \
  --config "$CFG"

cat > "$CFG" <<YAML
max_events: 12abc
YAML
expect_error "trailing characters in YAML max_events" \
  "invalid value '12abc' for 'max_events' in $CFG line 1: expected a non-negative integer" \
  --config "$CFG"

cat > "$CFG" <<YAML
timeframe_duration: [1, 2]
YAML
expect_error "YAML list where a number is expected" \
  "invalid value '<list>' for 'timeframe_duration' in $CFG line 1: expected a positive number" \
  --config "$CFG"

cat > "$CFG" <<YAML
sources:
  - name: bg1
    input_files: background.edm4hep.root
YAML
expect_error "single YAML file name instead of a list" \
  "invalid value 'background.edm4hep.root' for 'input_files' of source 'bg1' in $CFG line 3: expected a list of file names" \
  --config "$CFG"

cat > "$CFG" <<YAML
sources:
  - name: bg1
    input_files:
      - background.edm4hep.root
      - [nested.edm4hep.root]
YAML
expect_error "nested list in YAML file names" \
  "invalid value '<list>' for 'input_files' of source 'bg1' in $CFG line 5: expected a file name" \
  --config "$CFG"

cat > "$CFG" <<YAML
sources:
  bg1:
    skip: -3
YAML
expect_error "invalid value in dictionary of sources" \
  "invalid value '-3' for 'skip' of source 'bg1' in $CFG line 3: expected a non-negative integer (value is negative)" \
  --config "$CFG"

# tree_name used to be ignored in YAML
cat > "$CFG" <<YAML
sources:
  - name: bg1
    tree_name: [events]
YAML
expect_error "YAML list where a tree name is expected" \
  "invalid value '<list>' for 'tree_name' of source 'bg1' in $CFG line 3: expected a string" \
  --config "$CFG"

expect_error "missing config file" \
  "cannot read config file '$WORKDIR/missing.yml'" \
  --config "$WORKDIR/missing.yml"

# --- valid values are still accepted ------------------------------------------

expect_accepted "valid source frequency" \
  "  Mean event frequency: 0.5 events/ns" \
  $IN --source:bg1:frequency 0.5

expect_accepted "valid source frequency in exponent notation" \
  "  Mean event frequency: 8.3e-05 events/ns" \
  $IN --source:bg1:frequency 8.3e-5

expect_accepted "zero source frequency" \
  "  Mean event frequency: 0 events/ns" \
  $IN --source:bg1:frequency 0

expect_accepted "valid source booleans and integers" \
  "  Generator status offset: 2000" \
  $IN --source:bg1:repeat_on_eof TRUE --source:bg1:static_events off \
  --source:bg1:status_offset 2000 --source:bg1:skip 0

expect_accepted "negative source status offset" \
  "  Generator status offset: -1000" \
  $IN --source:bg1:status_offset -1000

expect_accepted "valid general options" \
  "Timeframe duration: 2000 ns" \
  $IN --random-seed 1 --nevents 5 --duration 2000

cat > "$CFG" <<YAML
max_events: 5
random_seed: 1
timeframe_duration: 2000.0
sources:
  - name: bg1
    mean_event_frequency: 0.000083
    beam_angle: -3.141592653589793
    repeat_on_eof: false
YAML
expect_accepted "valid YAML configuration" \
  "  Mean event frequency: 8.3e-05 events/ns" \
  --config "$CFG" $IN

# Command-line values override YAML, also when they equal the built-in default
cat > "$CFG" <<YAML
sources:
  - name: bg1
    input_files: [$WORKDIR/does_not_exist.edm4hep.root]
    mean_event_frequency: 0.5
    repeat_on_eof: true
YAML
expect_accepted "default frequency overrides YAML" \
  "  Mean event frequency: 1 events/ns" \
  --config "$CFG" --source:bg1:frequency 1.0
expect_accepted "false overrides true in YAML" \
  "  Repeat on EOF: false" \
  --config "$CFG" --source:bg1:repeat_on_eof false
expect_accepted "YAML value without command-line override" \
  "  Repeat on EOF: true" \
  --config "$CFG" --source:bg1:frequency 1.0

cat > "$CFG" <<YAML
output_file: yaml.edm4hep.root
max_events: 50
random_seed: 1
timeframe_duration: 1000.0
bunch_crossing_period: 20.0
global_phase: 0.25
crossings_per_rev: 1000
abort_gap: 50
filled_crossings: 4
sources:
  - name: bg1
    input_files: [$WORKDIR/does_not_exist.edm4hep.root]
YAML
# Each option must win over YAML, whether it comes before or after --config
while IFS='|' read -r option value line; do
  expect_accepted "$option before --config overrides YAML" "$line" \
    "$option" "$value" --config "$CFG"
  expect_accepted "$option after --config overrides YAML" "$line" \
    --config "$CFG" "$option" "$value"
done <<OPTIONS
--output|$WORKDIR/cli.edm4hep.root|Output file: $WORKDIR/cli.edm4hep.root
--nevents|500|Max events: 500
--random-seed|7|Random seed: 7
--duration|3000|Timeframe duration: 3000 ns
--bunch-period|10|Bunch crossing period: 10 ns
--global-phase|0.75|Crossing global phase: 0.75
--crossings-per-rev|900|Crossings per revolution: 900
--abort-gap|60|Abort gap: 60 crossings
--filled-crossings|2|Filled crossings: 2
OPTIONS
expect_accepted "YAML value without general option" "Max events: 50" \
  --config "$CFG" --random-seed 7

echo
echo "$npass passed, $nfail failed"
[ "$nfail" -eq 0 ]
