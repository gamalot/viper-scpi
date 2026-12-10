# Status and errors

[Documentation home](README.md)

## The IEEE 488.2 status model

```
 Error queue ──────────────► EAV (bit 2) ─┐
 STATus:QUEStionable summary ► QUES (bit 3) ┤
 Reply waiting ─────────────► MAV (bit 4) ─┤      Status Byte (*STB?)
 ESR & ESE ≠ 0 ─────────────► ESB (bit 5) ─┼──► & SRE ≠ 0 ──► MSS/RQS (bit 6)
 STATus:OPERation summary ──► OPER (bit 7) ┘
```

| Register | Read | Write | Cleared by |
| --- | --- | --- | --- |
| Status byte | `*STB?` (MSS in bit 6), serial poll (RQS in bit 6) | -- | the conditions behind its bits |
| Service request enable | `*SRE?` | `*SRE <0..255>` (bit 6 ignored) | -- |
| Event status register (ESR) | `*ESR?` (clears it) | `viper_scpi_event_set()` | `*ESR?`, `*CLS` |
| Event status enable | `*ESE?` | `*ESE <0..255>` | -- |

ESR bits: OPC 0 (`*OPC`, -800..-899), RQC 1 (-700..-799), QYE 2 (-400..-499),
DDE 3 (-300..-399 and positive device codes), EXE 4 (-200..-299), CME 5
(-100..-199), URQ 6 (-600..-699, or yours via `viper_scpi_event_set()`), PON 7
(-500..-599; set by `viper_scpi_init()`). The event classes follow SCPI-99
21.8.

Pushing an error sets its ESR bit automatically. A controller that wants a
service request on any error sends `*ESE 60;*SRE 32` (CME|EXE|DDE|QYE into ESB,
ESB into MSS).

`PON` is set at initialisation, so the first `*ESR?` after power-on reads 128
(or more). That is required by IEEE 488.2 and tells the host that the device
restarted.

## Service requests

The library tracks every rising edge of `STB & SRE` as it happens -- after each
command, each error and each change of the output queue -- and
`viper_scpi_take_service_request()` reports each one once. See
[Transports](transports.md#srq-and-serial-poll) for raising SRQ and for serial
polls.

## The SCPI STATus subsystem

Two register sets, OPERation and QUEStionable, each with condition, event,
enable and two transition filters. 16 bits each; bit 15 is always 0.

```
 condition ──► transition filter ──► event (latched) ──► & enable ──► summary bit in STB
             PTR: 0→1, NTR: 1→0
```

Commands (built in; a user tree may override them):

| Command | Effect |
| --- | --- |
| `STATus:OPERation[:EVENt]?` | event register, then clears it |
| `STATus:OPERation:CONDition?` | condition register |
| `STATus:OPERation:ENABle <n>` / `?` | enable mask, 0..32767 |
| `STATus:OPERation:PTRansition <n>` / `?` | 0→1 filter |
| `STATus:OPERation:NTRansition <n>` / `?` | 1→0 filter |
| the same under `STATus:QUEStionable` | |
| `STATus:PRESet` | enables 0, PTR all ones, NTR 0 (also the power-on state) |

`*CLS` clears both event registers; `STAT:PRES` leaves events and conditions
alone.

The instrument reports its state by setting condition bits; transitions,
latching, summaries and service requests follow:

```c
/* SCPI-99 bit assignments: OPERation 4 = MEASuring, QUEStionable 1 = CURRent */
#define OPER_MEAS (1u << 4)
#define QUES_CURR (1u << 1)

viper_scpi_status_condition(ctx, VIPER_SCPI_STATUS_OPER, OPER_MEAS, measuring ? OPER_MEAS : 0);
viper_scpi_status_condition(ctx, VIPER_SCPI_STATUS_QUES, QUES_CURR, overcurrent ? QUES_CURR : 0);
```

A host that wants a service request when a measurement finishes:
`STAT:OPER:PTR 0;NTR 16;ENAB 16;*SRE 128` (event on MEASuring 1→0, OPER summary
into MSS).

## The error queue

Every failed command leaves an entry; the controller reads them oldest first
with `SYSTem:ERRor?` (`<code>,"<text>"`; `0,"No error"` when empty).
`SYSTem:ERRor:COUNt?` tells how many are queued. The queue holds
`VIPER_SCPI_ERROR_QUEUE_SIZE` (8) entries; when it is full the newest entry
becomes `-350,"Queue overflow"`, as the standard requires. `*CLS` empties it.

`SYSTem:ERRor?`, `*ESR?` and `STATus:...:EVENt?` clear what they report only
for a reply that reaches the controller whole. If any of the message's reply
is dropped -- a `write` that takes less, a reply larger than `output_size`
(also when a later query of the same message overflows it), or a device clear
before the message ends -- the entry or the register bits stay for the next
read, next to the -321. Within one message each `SYSTem:ERRor?` reports the
next entry, and `SYSTem:ERRor:COUNt?`, EAV and `viper_scpi_error_count()`
leave out the ones reported; they leave the queue when the reply is complete.
`*CLS` clears for good, whatever happens to the reply.

From C:

| Function | Use |
| --- | --- |
| return a code from a callback | the normal way |
| `viper_scpi_error_push(ctx, code)` | more than one error, or outside a command |
| `viper_scpi_error_push_info(ctx, code, "detail")` | with text appended to the message |
| `viper_scpi_error_pop()` / `_pop_info()` | read entries from C (e.g. a front-panel display) |
| `viper_scpi_error_count()`, `_clear()` | |

### Your own error codes and texts

SCPI reserves positive codes for the device. Give them texts in the
configuration; the table is searched before the built-in texts, so it can also
reword a standard code:

```c
static const viper_scpi_error_text_t my_errors[] = {
    { 101, "Relay stuck" },
    { 102, "Overtemperature" },
    { 0, NULL }
};
/* cfg: .error_texts = my_errors */
```

### Detail text

```c
if (v > 30.0) {
    return viper_scpi_fail(ctx, VIPER_SCPI_RES_ERR_OUT_OF_RANGE, "VOLT max is 30 V");
}
```

`viper_scpi_fail()` queues the code with its detail and returns the code;
the library recognises it on the way out and does not queue it a second time.
It works in stream handlers too, where it stops the block, and outside a
callback, where it simply queues.

## One type for every error number

`viper_scpi_result_t` is an `int16_t`: 0 for success, the negative standard
numbers, and positive device-defined ones (SCPI-99 21.8.2), all of
-32768..32767. Callbacks return it, `viper_scpi_error_push()` takes it,
`viper_scpi_error_pop()` returns it and `viper_scpi_error_text_t.code` holds
it, so a device code needs no cast anywhere, in C++ either:

```c
static viper_scpi_result_t relay(viper_scpi_context_t *ctx)
{
    if (relay_stuck()) {
        return 101;                /* "Relay stuck", from my_errors */
    }
    return VIPER_SCPI_RES_OK;
}
```

`SYSTem:ERRor?` then answers `-222,"Data out of range;VOLT max is 30 V"`. The
detail string is **not copied**: pass a string literal or other static storage,
never a stack buffer.

## Built-in error codes

| Code | Text | Raised by the library when |
| --- | --- | --- |
| -100 | Command error | (for your use) |
| -102 | Syntax error | malformed header or parameter list, unterminated string or parenthesis, a block that does not start a parameter (`a #13xyz`), text after a block |
| -104 | Data type error | a parameter of the wrong kind |
| -108 | Parameter not allowed | too many parameters (a streamed block counts); a parameter after a streamed block |
| -109 | Missing parameter | a required parameter is absent |
| -112 | Program mnemonic too long | more than `VIPER_SCPI_MAX_RECURSION_DEPTH` (8) mnemonics in a header, the inherited path included (with `VIPER_SCPI_OPT_RELATIVE_FALLBACK` the header is then tried from the root) |
| -113 | Undefined header | no such command, or the wrong form (query/command) |
| -114 | Header suffix out of range | (for your callbacks) |
| -131 | Invalid suffix | unknown or disallowed unit |
| -160 / -161 | Block data error / Invalid block data | a message ended inside a block (after its `#`, in its length or data); a lone `#` before `;`, `,` or whitespace; an incomplete definite block (`#1;`, `#1 5`) |
| -200 | Execution error | (for your use) |
| -220 | Parameter error | invalid arguments to a parser (a programming error) |
| -222 | Data out of range | a number outside its range |
| -224 | Illegal parameter value | an unknown choice; NAN in a range |
| -321 | Out of memory | a reply larger than `output_size` |
| -350 | Queue overflow | the error queue was full (sets DDE) |
| -363 | Input buffer overrun | a message larger than `VIPER_SCPI_BUFFER_SIZE`; input while busy |
| -400 | Query error | a second generated block in one reply |
| -410 | Query INTERRUPTED | a new message over an unread reply |
| -420 | Query UNTERMINATED | (pushed by the transport) a read with nothing queued |
| -440 | Query UNTERMINATED after indefinite response | a query after `*IDN?` (also one in `cfg.common`) in the same message (IEEE 488.2 6.5.7.5.7); it is not answered |
| -500 / -600 / -700 / -800 | Power on / User request / Request control / Operation complete | (for your use: the SCPI-99 event classes) |

What these usually mean when they show up unexpectedly: see
[Troubleshooting](troubleshooting.md).
