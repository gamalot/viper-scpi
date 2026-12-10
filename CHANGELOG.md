# Changelog

All notable changes to viper-scpi. Versions follow [Semantic Versioning](https://semver.org/);
while the major version is 0, a minor release may contain breaking changes,
and those are marked **Breaking**. Each release is tagged `vX.Y.Z`.

## [Unreleased]

## [0.7.0] - 2026-12-10

Fixes from a third full review. No source change is needed to upgrade, but
some results change, hence the minor version (`find_package()` asks for
0.7): input that was accepted wrongly is now `-102`, a replaced `*IDN?` now
ends the reply like the built-in one, and `viper_scpi_init()` now returns
`-102` for a `cfg.common` pattern that could never match. The context
grows by 8 bytes; the library by about 0.6 KB (arm-none-eabi-gcc `-Os`).

### Fixed

- `viper_scpi_init()` took hours on a tree whose lists lead back to an
  earlier list (a cycle), since 0.6.3: it checked each list once per way to
  reach it. Each list is now checked once on each path.
- `SYSTem:ERRor?`, `*ESR?` and `STATus:...:EVENt?` lost what they reported
  when a later query of the same message overflowed the reply (-321), which
  drops the whole reply, or when a device clear dropped it. Error entries now
  leave the queue only when the reply is complete, and cleared register bits
  are set again if the reply is dropped. Within a message, each
  `SYSTem:ERRor?` still reports the next entry, and `SYSTem:ERRor:COUNt?`,
  EAV and `viper_scpi_error_count()` leave out the reported ones.
- A stream handler that called `viper_scpi_device_clear()` in ABORT got ABORT
  again, without end if it cleared each time; one that cleared once had the
  old command header run again as a new message.
- A stream handler that cleared the device in BEGIN or DATA, in the
  message-exchange model, left the rest of the declared block expected: the
  next message was swallowed as block data. The rest of the bytes of that
  input call are dropped now, and the next call starts a new message (the
  stream model still drops the rest of the message, as its sender knows
  nothing of the clear).
- `viper_scpi_device_clear()` from a command callback (or a deferred one
  when resumed) left the rest of the message to run and the reply readable,
  including what the callback wrote after the clear. The message now ends
  there and that output is dropped. `viper_scpi_input_discard()` from a
  command callback no longer ends the running message.
- Configuration limits given as expressions with operators weaker than a
  comparison (`?:`, `|`) were not parenthesised in six comparisons and the
  range checks of `scpi_config.h`, against what that header says. CI now
  builds with such values.
- A unit table's own `split()` returning a very large multiplier overflowed a
  stack buffer while the number was converted. The multiplier is now
  clamped (beyond 10^±3000 every double is 0 or infinity anyway).
- The parameters before a streamed block were checked more loosely than in a
  buffered line: `,#9...`, a missing `,` before the block and a parameter
  too many were accepted. They follow the same rules now (-102, -108), and
  the block is then skipped without a handler call instead of falling back to
  the line buffer (-363 for a large block). Text after a streamed block
  other than `,<parameter>` is -102, as in a buffered line, not -108.
- A block that did not start a parameter (`a #13x,y`) was read as text, and
  a `,` inside its bytes split parameters. It is -102 now.
- CR and NUL inside a block header (`#1\r5abcde`) were deleted, joining the
  digits around them into a different length. White space now ends the
  header; only white space up to the message end still counts as a message
  that ended inside the header (`#1\r\n`, -161).
- An `*IDN?` replaced through `cfg.common` did not end the reply: a later
  query of the same message was answered instead of -440.
- `viper_scpi_serial_poll()` and `viper_scpi_status_byte()` called while a
  callback runs reported MAV for a reply that cannot be read yet (`*STB?`
  still counts it, as IEEE 488.2 sees the output queue).
- A callback that popped an older error after `viper_scpi_fail()` and then
  returned the failed code had it queued twice.
- An unclosed parenthesis in a parameter swallowed the rest of the command's
  parameters without an error. It is -102 now.
- `cfg.common` patterns with brackets, a `#` suffix or a `:` passed
  `viper_scpi_init()` but could never match. `viper_scpi_init()` returns
  -102 for them now.
- `-500`, `-600`, `-700` and `-800` read as "Device-specific error"; they
  have their SCPI-99 texts now ("Power on", "User request", "Request
  control", "Operation complete").

### Changed

- The input-discard documentation says that a message whose first command
  streams a block is executing from the end of the block's length on, so it
  has already ended an unread reply (-410) before the data arrives.

## [0.6.3] - 2026-11-03

No source change is needed to upgrade from 0.6.2. One result changes: if a
node pattern in the configuration is malformed, `viper_scpi_init()` now
returns `-102` instead of `0`, with the context initialised as before.

### Changed

- `viper_scpi_init()` checks the patterns of `cfg.root` (with all children)
  and `cfg.common` and returns `-102` if one is malformed: nested brackets
  (`[:A[:B]]`), an unclosed or stray bracket, an empty mnemonic. Such a node
  never matched, silently; the context is still initialised as before, so
  only code that checks the result sees a difference.
- README: the limitations are restated as they are (the floating-point note
  moved to the configuration section and now names
  `viper_scpi_param_number()`, which links it too), and the
  `find_package()` example asks for 0.6 instead of 0.2, which the package
  refuses.

## [0.6.2] - 2026-11-03

No API or behaviour change: upgrading from 0.6.1 needs no source change.

### Changed

Two optimisations of 0.6.1 are taken back: in the one firmware using the
library (TI Arm Clang, `-O2`, message-exchange model) they cost flash and
saved no time anyone could see, since a query's time is the USB round trip.
The division-free integer code stays: it is no larger than division.

- A text response value is written after its separator again instead of
  being copied next to it, which only saved a `write()` call on the stream
  model (`*IDN?` makes 8 calls again).
- Header resolution no longer checks a sibling's first letter before calling
  the matcher (`SYST:ERR?` with a 21-node user tree: 8946 -> 10783 cycles
  on Cortex-M0+, still below 0.6.0's 11174).
- Together about 320 B less code with clang `-O2` for Cortex-M0+, 70 B
  above 0.6.0. The configuration guide now shows that the optimisation
  level matters far more: the library is 24.1 KB at `-O2` and 16.5 KB at
  `-Os` (clang 18).

## [0.6.1] - 2026-11-03

The efficiency and structure findings of the second full code review. No
API or behaviour change: upgrading from 0.6.0 needs no source change.

### Changed

- No division in the integer code: decimal output divides by 10 with shifts
  and adds, non-decimal input shifts, and the error queue wraps by
  subtraction. Integer-only firmware on Cortex-M0+ no longer links the C
  library's divide helpers; a 10-digit integer response takes about 530
  cycles instead of 2710.
- Fewer `write()` calls on the stream model: the separator travels with
  the value (and with a short text value), so `*IDN?` makes 5 calls instead
  of 8, three integers 4 instead of 6.
- Header resolution skips a sibling whose first mnemonic cannot match
  before calling the matcher, and the service-request update returns early
  while no request is enabled (the default). Commands take 10-33 % fewer
  cycles on Cortex-M0+ (`SYST:ERR?` with a 21-node user tree: 11174 ->
  8859).
- Starting a program message and calling a command callback each happen in
  one place: the streamed first command, the line executor, the user common
  commands and the resumed deferred command share them. The documentation
  of `viper_scpi_defer()` now says that a stream handler cannot defer.
- The code sizes in the configuration guide are measured again for this
  release (an integer-only program on Cortex-M0+: 10.4 KB).

## [0.6.0] - 2026-11-03

The remaining 20 findings of the second full code review, mostly where the
library departed from IEEE 488.2 / SCPI-99. No source change is needed to
upgrade from 0.5; four behaviours change, marked **Behaviour change** or
listed here:

- A query after `*IDN?` in the same message is -440 and not answered.
- Pushing -500, -600, -700 or -800 sets PON, URQ, RQC or OPC in the ESR.
- `VIPER_SCPI_MAX_RECURSION_DEPTH` below 3 is a compile error.
- `VIPER_SCPI_DOUBLE_DIGITS` defaults to `DBL_DIG` (still 15 where double
  is binary64; 6 where it is binary32).

### Fixed

- A query after `*IDN?` in the same message is now -440 (Query
  UNTERMINATED after indefinite response, IEEE 488.2 6.5.7.5.7) and is not
  answered: `*IDN?;*OPC?` used to append `;1` to the firmware field. With
  `VIPER_SCPI_OPT_EOM_MESSAGES` each line starts afresh, so `*IDN?<LF>*OPC?`
  still gets both answers. **Behaviour change.**
- `SYSTem:ERRor?`, `*ESR?` and `STATus:...:EVENt?` clear what they report
  only once their reply was written or queued: a reply cut short by a short
  `write` or by `output_size` used to lose the error or the event bits for
  good. `*ESR?` and `EVENt?` clear only the bits they reported.
- `*CLS` re-evaluates the service request before calling `cfg.clear`, so an
  event the hook raises is a new request.
- `viper_scpi_fail()` called twice in one callback queued the first code a
  second time when the callback returned it.
- `viper_scpi_error_push()` sets PON, URQ, RQC and OPC for the SCPI event
  classes -500, -600, -700 and -800 (SCPI-99 21.8); they set no ESR bit
  before. New constant `VIPER_SCPI_ESR_RQC`.
- More than 255 pending operations (`viper_scpi_op_begin()`) made `*OPC`,
  `*OPC?` and `*WAI` complete early; the count is 16-bit now.
- `viper_scpi_suffix()` in a `cfg.common` callback returned the previous
  tree command's suffixes instead of the default.
- With `VIPER_SCPI_OPT_RELATIVE_FALLBACK`, a relative header whose inherited
  path made it longer than `VIPER_SCPI_MAX_RECURSION_DEPTH` failed with -112
  instead of being tried from the root.
- A limit given as an expression (`-DVIPER_SCPI_ERROR_QUEUE_SIZE=10-2`) was
  used unparenthesised and corrupted memory; every use is parenthesised, and
  a CI step builds the tests that way.
- `VIPER_SCPI_MAX_RECURSION_DEPTH` 1 or 2 made the built-in `SYSTem:ERRor`
  and `STATus` commands unreachable; the minimum is 3 now (compile error).
- `viper_scpi_param_integer()` with a unit table refused `#H`/`#Q`/`#B`/`0x`
  numbers (-104, -131); they give the count directly as without one.
- A multiplier prefix was applied after `strtod()`, a second rounding:
  `0.07MF` was not the same double as `7E-5` and failed a limit of `7e-5`.
  The prefix now goes into the exponent before the one conversion, as the
  documentation always claimed.
- The double parsers refused numbers of 48 characters or more (-104), even
  `0000...1.5`; any length is accepted now (IEEE 488.2 7.7.2), rounded
  exactly up to 40 significant digits.
- White space around the exponent marker (`1.5 E3`, `1.5E -3`, IEEE 488.2
  7.7.2.2) was refused.
- Unit names with digits, `/`, `.` or `-` (`V/S`, `M2`) could never match;
  IEEE 488.2 7.7.3 suffixes are accepted now.
- A unit table without its parser or list (`{ .list = l }`) crashed on the
  first parameter; the parsers return -220 for it.
- `scpi_float.c` did not build with avr-libc (no `localeconv()`, no
  `HUGE_VAL`): parsing no longer depends on the locale's radix character, and
  INF comes from `INFINITY`.
- Where double is binary32 (avr-gcc), responses printed 15 digits of binary32
  noise (`0.1` read back as `0.100000001490116`). `VIPER_SCPI_DOUBLE_DIGITS`
  defaults to 0, which means `DBL_DIG` (15 for binary64 as before, 6 for
  binary32), and `viper_scpi_result_double_digits()` stops at 9 there.
- INF and NAN are recognised from their bit patterns, so `-ffast-math`
  builds answer `9.91E+37` and -224 instead of garbage; a C library without
  floating-point `printf` gives -200 instead of an empty or `.` response.
- A locale whose radix character is several bytes (ps_AF) made responses
  read `1..5` and parameters fail; responses now collapse it to one `.`.

## [0.5.1] - 2026-11-03

### Fixed

The six most serious findings of a second full code review. No API
change; one behaviour follows the standard more closely (a refused
message no longer ends the suspended message's reply with -410).

- With `VIPER_SCPI_OPT_EOM_MESSAGES`, an LF right after a streamed block (or
  after the rest of a unit whose handler failed) did not start the next line
  at the root: `MMEM:DATA #13abc<LF>VOLT?` ran `MMEM:VOLT?`. The LF is now
  kept like any other separating LF. (A regression in 0.3.0.)
- White space after a streamed block did not count as a parameter boundary,
  so a block after it was not framed as a block and its bytes could run as
  commands (`MMEM:DATA #13abc #19;*RST` ran `*RST`).
- A stream handler that calls `viper_scpi_device_clear()` -- for example
  from a USB stack it services while it waits -- left the library feeding
  the rest of the block to the command parser. Now the rest of the block
  and of the message is dropped, without an ABORT to that handler and
  without an error.
- With `VIPER_SCPI_BUFFER_SIZE` 65535, a message filling the buffer whose
  last command suspended (`*WAI`, `*OPC?`, `viper_scpi_defer()`) ran again
  from its start on every resume, endlessly with `*OPC?`. (A regression in
  0.4.0, from the 16-bit resume offset.)
- Message-exchange model: the NL of the NL^END that ends a message became
  the last byte of an indefinite `#0` block (IEEE 488.2 7.7.6.2). LFs
  earlier in the block are still data. (A regression in 0.3.0.)
- A message refused while another one was suspended still ended that
  message's reply with -410 when the refused message finished after the
  suspension did, so whether the host got its `*OPC?` answer depended on
  when the firmware called `viper_scpi_poll()`. A refused message never
  interrupts a reply now; it is reported as -363 as before.

### Changed

- `tests/test_bigbuf` builds the library with `VIPER_SCPI_BUFFER_SIZE` 65535
  and runs the overlapped commands at that limit.

## [0.5.0] - 2026-11-03

Both items of section 6 of `docs/IMPROVEMENTS.md`, found while moving the
MSPM0 firmware to 0.4.0: integer-only firmware that uses no unit table no
longer links the unit parser, and the two spec types share one member order.

Upgrading from 0.4: write `.units = &viper_scpi_units_volt` (with `&`), wrap
a unit list of your own with `VIPER_SCPI_UNIT_TABLE()`, and reorder any
`viper_scpi_integer_t` written by position to `min, max, def, units, flags,
exp10`. Specs written with designated initialisers and without units need
no change.

### Breaking

- Unit tables are `viper_scpi_unit_table_t` objects, which carry the unit
  parser, and specs point to one: `.units = &viper_scpi_units_volt` (was
  `viper_scpi_units_volt`). A table of your own wraps its list:
  `static const viper_scpi_unit_table_t t = VIPER_SCPI_UNIT_TABLE(list);`.
  In exchange, `viper_scpi_param_integer()` and `_number()` with `units` NULL
  no longer link `src/scpi_units.c` (about 1.1 KB on Cortex-M0+); the
  parsers reach it only through a table.
- `viper_scpi_integer_t` has the members of `viper_scpi_number_t` in the same
  order, `min, max, def, units, flags`, then `exp10` (was `min, max, def,
  exp10, flags, units`). Designated initialisers are unaffected; a spec
  written by position must be reordered, and the compiler rejects most
  mistakes (an integer where `units` now is).

### Changed

- Every spec in the README, `docs/` and the header comments is written with
  designated initialisers, which also spell the same in both spec types.
  C++ users need C++20 for those (members in declaration order, and all of
  them under `-Wextra`) or write the spec by position.
- `docs/configuration.md` says which parsers link `scpi_float.c` and
  `scpi_units.c`; the CI link test adds an integer-only program without unit
  tables and fails if `scpi_units.o` is linked, and the C++ check builds as
  C++11 and C++20.

## [0.4.0] - 2026-11-02

API cleanup from the rest of the code review: one type for error numbers,
one spec-driven parser for range-checked numbers (with an integer-only
variant that takes units), a smaller context and a shallower stack.

Upgrading from 0.3: callbacks declared with `viper_scpi_result_t` compile
unchanged. Drop any use of `VIPER_SCPI_RES_QUEUED` (`return
viper_scpi_fail(...)` keeps working), and replace each removed `*_kw`,
`*_kw_ex` or `*_unit*` call with a const spec and `viper_scpi_param_number()`
or `viper_scpi_param_integer()`. Add `src/scpi_units.c` if you list the
sources yourself.

### Breaking

- `viper_scpi_result_t` is an `int16_t` instead of an enum, and it is the one
  type of every error number in the API: callbacks and stream handlers
  return it, `viper_scpi_error_push()`, `_push_info()`, `viper_scpi_fail()`,
  `viper_scpi_error_message()` and `viper_scpi_error_text()` take it,
  `viper_scpi_error_pop()` and `_pop_info()` return it, and
  `viper_scpi_error_text_t.code` holds it. A device-defined code is returned
  as it is (`return 101;`), which did not compile in C++. Code that declares
  its callbacks with `viper_scpi_result_t` compiles unchanged; code that
  stored error numbers in an `int` and passes them on may now see
  `-Wconversion` warnings. The `VIPER_SCPI_RES_*` names remain, as constants.
- `VIPER_SCPI_RES_QUEUED` is gone. `viper_scpi_fail()` returns the code it
  queued, and the library does not queue it again when the callback returns
  it. The constant (0x10000) did not fit an `int`, which made the header
  ill-formed on 16-bit-int targets (AVR, MSP430).
- Codes outside -32768..32767 can no longer be passed (they were queued as
  -200); the type rules them out.
- The range, keyword and unit shorthands are removed:
  `viper_scpi_param_double_kw()`, `_double_kw_ex()`, `_int32_kw()`,
  `_int32_kw_ex()`, `_double_unit()`, `_double_unit_kw()` and
  `_double_unit_kw_ex()`. Use a const spec with `viper_scpi_param_number()`
  or `viper_scpi_param_integer()`: `{ min, max, def, units, flags }`, with
  `VIPER_SCPI_NUM_UPDOWN` in `flags` for the `_ex` behaviour. A spec with
  `units` NULL takes a bare number; for a number with units and no range use
  `-HUGE_VAL`/`HUGE_VAL` limits (MIN/MAX are then accepted too).

### Added

- `viper_scpi_param_number()` and `viper_scpi_param_integer()`: one const
  spec (`viper_scpi_number_t` / `viper_scpi_integer_t`) gives range,
  default, units and whether `UP`/`DOWN` are accepted, so a setting and its
  `MIN`/`MAX` query share one definition. The integer parser returns a count
  of 10^`exp10` base units and takes decimals, exponents and units without
  floating point (`VOLT 1.5`, `VOLT 1500 MV` give 1500 with `exp10 = -3`),
  which integer-only firmware could not accept before. They replace the
  seven `*_kw`/`*_kw_ex`/`*_unit*` functions (see Breaking).

### Changed

- Header resolution matches required mnemonics in a loop and recurses only
  for optional ones that are consumed: the worst-case stack fell from about
  1960 to about 1190 bytes on Cortex-M0+, a typical command from about 630 to
  550.
- The context is 356 bytes on Cortex-M instead of 444 (424 instead of 664 on
  a 64-bit host): parameter and path tokens are 16-bit offsets into the line
  buffer, the path holds one entry fewer, the copy of `cfg.user_data` is gone
  and the fields used for every input byte come first. The library code is
  about 580 bytes smaller on Cortex-M0+ as a result. `VIPER_SCPI_BUFFER_SIZE`
  is limited to 65535 and `VIPER_SCPI_MAX_PARAMS` to 255 (compile errors).
- The unit tables and prefix handling moved from `scpi_float.c` to the new
  `src/scpi_units.c` (add it if you list the sources yourself); the CI link
  test checks that integer parsing with units links no soft-float helpers.
- A CI step builds and runs a C++ program against the headers.

## [0.3.0] - 2026-11-02

Fixes from a full code review, and API additions. The API is source
compatible with 0.2.x; a few behaviours change to follow IEEE 488.2 and
SCPI-99, marked **Breaking** below.

### Breaking (behaviour)

- Integer parameters accept decimal numbers and round them (`COUNT 1.5` is
  2, was -104); booleans accept a number (non-zero is ON).
- CR, NUL and the other control bytes are white space instead of being
  dropped (`VOLT<CR>5` sets 5; `VOLT 1<CR>2` is -104, was 12).
- An incomplete definite block (`#1;`, or a message ending in its length
  digits) is -161 instead of text passed to the command.
- `*ESE`/`*SRE` with a second parameter are -108 instead of using the first.
- A relative header after a streamed command inherits its path instead of
  resolving from the root.
- Built-in commands report a wrong form before surplus parameters
  (`SYST:VERS 5` is -113, was -108).
- In the message-exchange model a LF inside an indefinite `#0` block is data.
- A short `write` ends the response message with -321.

### Fixed

- Input framing is decided in one place for every byte, also for bytes that
  are not kept. As a result:
  - A message refused while another is suspended (`*WAI`, `*OPC?`) is dropped
    whole and reported once as -363, even if the suspension ends before its
    last byte arrives. Before, its tail ran as a separate command (`SOUR2:`
    refused, then `VOLT 30` set channel 1), and a LF inside a refused block
    let block data run as commands.
  - After a streamed block, the rest of a command with a surplus parameter is
    skipped with strings and blocks recognised; a `;` inside them no longer
    starts a command (`MMEM:UPL #15hello,'a;*RST'` ran `*RST`).
  - A message that ends inside a block's length digits (`RAW #1<LF>`,
    `RAW #1<CR><LF>`) is dropped with -161 like one that ends right after the
    `#`; an incomplete definite block inside a message (`#1;`, `#25x`) is
    -161 instead of being passed on as text.
  - In the message-exchange model a LF inside an indefinite `#0` block is
    block data; the block ends at EOM (IEEE 488.2 NL^END). Before, binary
    data containing 0x0A was cut and its tail executed.
  - The input state machine and the line executor agree on where a block
    starts after a block's last byte.
- CR, NUL, VT, FF and the other control bytes are IEEE 488.2 white space
  instead of being deleted: `VOLT 1<CR>2` is -104, not 12, and `VOLT<CR>5`
  sets 5. `\r\n` still ends a line.
- A response message is ended in one place. A streamed first command's reply
  is terminated (and dropped whole after -321) when the rest of the message is
  dropped with -161 or -363 or by `viper_scpi_input_discard()`; before, it was
  handed out without its `\n` and glued to the next reply.
- The partial reply of a running or suspended message no longer raises MAV for
  service requests, serial polls and `viper_scpi_output_read()` (*STB? inside
  the message still sees it). A suspended `*IDN?;INIT;*WAI` with `*SRE 16`
  raised an SRQ for a reply that could not be read.
- `viper_scpi_output_discard()` during a suspended message no longer makes
  the resumed reply start with `;`.
- A relative header after a streamed command inherits its path (SCPI-99
  6.2.4) instead of being resolved from the root, which could run a root node
  of the same name.
- A line of only white space is not a message and no longer interrupts a
  reply with -410.
- `viper_scpi_error_pop()`, `_pop_info()` and `_clear()` update the
  service-request state, so a later request from another source is not lost;
  a request whose reason went away before it was taken is no longer reported.
- Queue overflow sets DDE in the ESR for the -350 it queues.
- Commas inside parentheses (expression data, SCPI channel lists such as
  `(@1,2,3)`) no longer split parameters.
- A streamed block longer than `SIZE_MAX` (16-bit `size_t`) is rejected with
  -222 instead of reporting a truncated length at BEGIN.
- Integer parameters take decimal numeric data and round it, half away from
  zero, in integer arithmetic (IEEE 488.2 7.7.2): `*ESE 32.0`, `*SRE 3.2E1`
  and `STAT:OPER:ENAB 16.0` were -104. Booleans take a number too (non-zero
  is ON, SCPI-99 7.3).
- `*ESE` and `*SRE` reject a second parameter with -108, like the STATus
  registers; it was silently ignored.
- `viper_scpi_param_string()` leaves its destination unchanged when it
  rejects a string (-104, -222); it used to overwrite it, and leave it
  without a NUL on -222.
- Unit prefixes scale by an exact power of ten, so `10US` is the same double
  as `10E-6` and a value on a range limit given in base units is accepted
  (`10US` with a minimum of 10e-6 was -222).
- `viper_scpi_param_int32_kw()` reports `NAN` as -224 and `INF`/`NINF` as
  -222, as documented and as the double parsers do (was -104).
- A path with more `#` mnemonics than `VIPER_SCPI_MAX_SUFFIXES` matches; the
  extra suffixes read as the default (it was -113).
- Doubles are parsed and formatted with '.' as the radix also when a hosted
  application has set a locale with a decimal comma (`VOLT 1.5` set 1, and
  replies read `2,25`).
- The overflow checks use `DBL_MAX` (a binary64 literal was out of range and
  never fired with a 32-bit `double`).
- `viper_scpi_result_block_fill()` writes the full length into the block
  header on 16-bit `size_t` targets (it wrote the length modulo 65536 and
  then produced every byte, so the host lost framing).
- A `write` hook that returns less than it was given ends that response
  message: the rest, terminator included, is not written and -321 is queued.
  The short count was ignored, so a host read a cut-off value (`12` for
  `12.5`) as a complete one.
- An error code outside -32768..32767 is queued as -200 instead of being
  wrapped into another code (40000 read back as -25536).
- The compile-time limits are checked: a value outside the documented range
  (for example `VIPER_SCPI_ERROR_QUEUE_SIZE` 256, which wrapped the queue
  count) is a compile error.

### Added

- `viper_scpi_expect(ctx, set_params, query_params)`: the usual first line of
  a callback; -113 for a form the command does not have
  (`VIPER_SCPI_NO_FORM`), -108 for surplus parameters. The built-in commands
  use it, so all of them now check the form before the parameters
  (`SYST:VERS 5` is -113 like `*IDN 5`, not -108).
- `cfg.common`: the instrument's own common commands (`*SAV`, `*RCL`,
  `*OPT?`, ...), searched before the built-in ones, which they may replace;
  `cfg.clear` is called by `*CLS`, and `cfg.self_test` gives `*TST?` its
  result (it always answered 0).
- `viper_scpi_defer()` and `viper_scpi_resumed()`: a slow query suspends its
  message and is called again by `viper_scpi_poll()` to write its result once
  no operation is pending, instead of blocking the main loop.
- `viper_scpi_fail(ctx, code, detail)` queues an error with detail and
  returns `VIPER_SCPI_RES_QUEUED`, so callbacks and stream handlers fail in
  one statement without queuing the error twice, also with device codes.
- `viper_scpi_init()` is a macro that passes `sizeof(viper_scpi_context_t)`
  to the new `viper_scpi_init_sized()`, which refuses (-220, context
  untouched) a context whose size differs from the library's: the library
  and the application were built with different limits. `(viper_scpi_init)`
  remains a function.
- `viper_scpi_input_until_busy()`: feeds a chunk up to the message that
  suspends execution and returns how many bytes it consumed, so a transport
  can keep pipelined commands instead of having them refused.

### Changed

- The context grew by 8 bytes on Cortex-M (444).
- Header resolution rejects a sibling whose required mnemonic starts with a
  different letter before parsing its pattern, and the relative-path
  fallback no longer copies the path (which linked `memmove` into every
  image).
- The documented stack figures were wrong: the worst case is about 2 KB, not
  1.4 KB (docs/configuration.md).

## [0.2.1] - 2026-11-01

### Fixed
- A message that ends right after a block's `#` (EOM, or LF on a stream
  transport) is dropped with `-161`, like one that ends later in the block;
  it used to run with `#` as the parameter (e.g. `-224` from a choice
  parser, or acted upon by a raw/string parameter). A `#` followed by `;`,
  `,` or whitespace now fails that command with `-161` as well. `#H`, `#Q`,
  `#B`, other `#`+letter text, `#0` and complete blocks are unchanged.

### Added
- `VIPER_SCPI_RES_ERR_SUFFIX_RANGE` (-114, "Header suffix out of range") for
  callbacks that reject a numeric suffix.
- Documentation guides in `docs/`, and `tools/docs_to_wiki.py` to publish them
  as the GitHub wiki.

## [0.2.0] - 2026-11-01

### Added
- Message-exchange output model for USBTMC, VXI-11, HiSLIP and GPIB device
  transports: queued replies read with `viper_scpi_output_read()`, MAV in the
  status byte, `-410` Query INTERRUPTED, `-321` for replies that do not fit,
  generated block responses (`viper_scpi_result_block_fill()`),
  `viper_scpi_device_clear()`, service-request edges
  (`viper_scpi_take_service_request()`) and `*TRG` through a trigger hook.
- `viper_scpi_input_discard()`: drop a partial message and keep the reply.
- `viper_scpi_serial_poll()` and `viper_scpi_rqs_delivered()`: RQS latched in
  the context for GPIB/USB488/VXI-11 serial polls.
- Overlapped commands: `viper_scpi_op_begin()/op_end()`, deferred `*OPC`,
  `*OPC?` and `*WAI` that suspend without blocking and resume from
  `viper_scpi_poll()`, `viper_scpi_busy()` for flow control.
- SCPI STATus subsystem (OPERation, QUEStionable, `STATus:PRESet`) with
  `viper_scpi_status_condition()`; summaries in status byte bits 7 and 3.
- Streaming block input for blocks larger than the line buffer
  (`viper_scpi_config_t.stream_nodes`).
- Device-specific error texts (`viper_scpi_config_t.error_texts`) and error
  detail (`viper_scpi_error_push_info()`, `viper_scpi_error_pop_info()`,
  `viper_scpi_error_text()`).
- `INFinity`, `NINFinity` and `NAN` in the double parsers; `UP`/`DOWN` through
  `viper_scpi_param_double_kw_ex()`, `_int32_kw_ex()`, `_double_unit_kw_ex()`.
- Opt-in leniencies in `viper_scpi_config_t.options`:
  `VIPER_SCPI_OPT_RELATIVE_FALLBACK`, `VIPER_SCPI_OPT_EOM_MESSAGES`.
- `viper_scpi_result_double_digits()` and `VIPER_SCPI_DOUBLE_DIGITS`.
- Version macros `VIPER_SCPI_VERSION_MAJOR/MINOR/PATCH` and
  `VIPER_SCPI_VERSION_STRING`; this changelog.
- Error codes `-131`, `-160`, `-161`, `-321`, `-400`, `-410`, `-420`.

### Changed
- **Breaking:** `viper_scpi_init()` sets PON in the ESR (IEEE 488.2
  11.5.1.1.2), so the first `*ESR?` after power-on reads 128.
- **Breaking:** double responses use an upper-case exponent and 15
  significant digits instead of 9 (`1E-06`, not `1e-06`).
- **Breaking:** a message that ends inside a definite-length block is dropped
  with `-161` instead of running the command (which saw `-104`).
- **Breaking:** `INF`, `NINF` and `NAN` are accepted by the double parsers
  where they were `-104`.
- **Breaking (message-exchange model):** LF and CR inside a quoted string are
  string data instead of message terminators.
- **Breaking:** the status byte reports the OPER (bit 7) and QUES (bit 3)
  summaries, and `*CLS` clears the STATus event registers.
- Integer responses are formatted without `snprintf`; all floating-point code
  is in `src/scpi_float.c`, so integer-only firmware links no printf/strtod.
- Integer parsing uses 32-bit arithmetic only (no 64-bit helpers on Cortex-M0).
- Keyword matching no longer calls `strlen()` per attempt.
- Configuration structs must be initialised with designated initializers:
  new fields are appended, and zero keeps the previous behaviour.

The context grew from 472 to 648 bytes (64-bit host, default limits).

## [0.1.0] - 2026-09-30

First version: tree-structured command dispatch with long/short forms,
`A[:B]:C` patterns and numeric suffixes, SCPI relative paths, parameter
parsers (integers in several radixes, doubles, units, MIN/MAX/DEF, booleans,
choices, strings, block data), IEEE 488.2 mandatory commands, the SCPI error
queue with `SYSTem:ERRor?`, and the stream output model.

[Unreleased]: https://github.com/gamalot/viper-scpi/compare/v0.7.0...HEAD
[0.7.0]: https://github.com/gamalot/viper-scpi/compare/v0.6.3...v0.7.0
[0.6.3]: https://github.com/gamalot/viper-scpi/compare/v0.6.2...v0.6.3
[0.6.2]: https://github.com/gamalot/viper-scpi/compare/v0.6.1...v0.6.2
[0.6.1]: https://github.com/gamalot/viper-scpi/compare/v0.6.0...v0.6.1
[0.6.0]: https://github.com/gamalot/viper-scpi/compare/v0.5.1...v0.6.0
[0.5.1]: https://github.com/gamalot/viper-scpi/compare/v0.5.0...v0.5.1
[0.5.0]: https://github.com/gamalot/viper-scpi/compare/v0.4.0...v0.5.0
[0.4.0]: https://github.com/gamalot/viper-scpi/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/gamalot/viper-scpi/compare/v0.2.1...v0.3.0
[0.2.1]: https://github.com/gamalot/viper-scpi/compare/v0.2.0...v0.2.1
[0.2.0]: https://github.com/gamalot/viper-scpi/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/gamalot/viper-scpi/releases/tag/v0.1.0
