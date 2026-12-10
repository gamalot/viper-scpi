/* Message-exchange model: output queue, MAV, -410, generated blocks,
 * device clear, service-request edges, *TRG. */
#include "test_util.h"

/* ---- A context with an output buffer, as USBTMC / VXI-11 would use ---- */

static char s_qbuf[64];
static viper_scpi_context_t q;
static int s_triggers;

/* byte[i] = i mod 256, so every byte can be checked without a reference */
static void fill_pattern(void *user, uint8_t *dst, uint32_t offset, size_t count)
{
    (void)user;
    for (size_t i = 0; i < count; i++) {
        dst[i] = (uint8_t)(offset + i);
    }
}

static viper_scpi_result_t cb_data(viper_scpi_context_t *ctx)
{
    static const viper_scpi_integer_t len = { .min = 0, .max = 1000000 };
    int32_t n;
    viper_scpi_result_t res = viper_scpi_param_integer(ctx, 0, &len, &n, NULL);

    if (res == VIPER_SCPI_RES_OK) {
        viper_scpi_result_block_fill(ctx, (uint32_t)n, fill_pattern, NULL);
    }
    return res;
}

static viper_scpi_result_t cb_two(viper_scpi_context_t *ctx)
{
    viper_scpi_result_block_fill(ctx, 3, fill_pattern, NULL);
    viper_scpi_result_block_fill(ctx, 3, fill_pattern, NULL);
    return VIPER_SCPI_RES_OK;
}

static viper_scpi_result_t cb_big(viper_scpi_context_t *ctx)
{
    /* Longer than s_qbuf on purpose. */
    viper_scpi_result_text(ctx, "0123456789012345678901234567890123456789");
    viper_scpi_result_text(ctx, "0123456789012345678901234567890123456789");
    return VIPER_SCPI_RES_OK;
}

static char s_str[32];

static viper_scpi_result_t cb_str(viper_scpi_context_t *ctx)
{
    if (viper_scpi_is_query(ctx)) {
        viper_scpi_result_string(ctx, s_str);
        return VIPER_SCPI_RES_OK;
    }
    return viper_scpi_param_string(ctx, 0, s_str, sizeof s_str, NULL);
}

/* BLKLen? <block>: the length of the block parameter. */
static viper_scpi_result_t cb_blklen(viper_scpi_context_t *ctx)
{
    const uint8_t *d;
    size_t n;
    viper_scpi_result_t res = viper_scpi_param_block(ctx, 0, &d, &n);

    if (res == VIPER_SCPI_RES_OK) {
        viper_scpi_result_uint(ctx, (uint32_t)n);
    }
    return res;
}

/* POP?: removes the oldest error not yet reported, answers its code. */
static viper_scpi_result_t cb_pop(viper_scpi_context_t *ctx)
{
    viper_scpi_result_int(ctx, viper_scpi_error_pop(ctx));
    return VIPER_SCPI_RES_OK;
}

/* SPOLl?: writes a value, then takes a serial poll as a transport would
 * while the callback services it. */
static uint8_t s_poll;

static viper_scpi_result_t cb_spoll(viper_scpi_context_t *ctx)
{
    viper_scpi_result_int(ctx, 7);
    s_poll = viper_scpi_serial_poll(ctx);
    return VIPER_SCPI_RES_OK;
}

/* CLEar?: clears the device (from a USB stack it services), then writes. */
static int s_clear_calls;

static viper_scpi_result_t cb_clear(viper_scpi_context_t *ctx)
{
    s_clear_calls++;
    viper_scpi_result_int(ctx, 1);
    viper_scpi_device_clear(ctx);
    viper_scpi_result_int(ctx, 2);         /* belongs to the cleared reply */
    return VIPER_SCPI_RES_OK;
}

static void on_trigger(viper_scpi_context_t *ctx)
{
    (void)ctx;
    s_triggers++;
}

static const viper_scpi_node_t q_root[] = {
    { "DATA", cb_data, NULL },
    { "TWO", cb_two, NULL },
    { "BIG", cb_big, NULL },
    { "STR", cb_str, NULL },
    { "BLKLen", cb_blklen, NULL },
    { "POP", cb_pop, NULL },
    { "SPOLl", cb_spoll, NULL },
    { "CLEar", cb_clear, NULL },
    VIPER_SCPI_NODE_END
};

static size_t never_write(void *user, const char *data, size_t len)
{
    (void)user;
    (void)data;
    CHECK(0 && "write must not be used in the message-exchange model");
    return len;
}

static const viper_scpi_config_t q_cfg = {
    .root = q_root,
    .write = never_write,
    .idn_manufacturer = "Acme",
    .idn_model = "Q",
    .idn_serial = "1",
    .idn_firmware = "2",
    .output_buffer = s_qbuf,
    .output_size = sizeof s_qbuf,
    .trigger = on_trigger,
};

static void q_setup(void)
{
    s_triggers = 0;
    (void)viper_scpi_init(&q, &q_cfg);
    viper_scpi_input_buffer(&q, "*ESR?\n", 6);   /* consume PON */
    {
        uint8_t tmp[8];
        bool end;
        (void)viper_scpi_output_read(&q, tmp, sizeof tmp, &end);
    }
}

static void q_send(const char *s)
{
    viper_scpi_input_buffer(&q, s, strlen(s));
    viper_scpi_end_of_message(&q);
}

/* Read the whole pending response in chunks of @p chunk bytes. */
static size_t q_read_all(char *dst, size_t size, size_t chunk, int *reads)
{
    size_t total = 0;
    bool end = false;

    *reads = 0;
    while (!end && total < size) {
        size_t max = (size - total < chunk) ? size - total : chunk;
        total += viper_scpi_output_read(&q, (uint8_t *)dst + total, max, &end);
        (*reads)++;
    }
    if (total < size) {
        dst[total] = '\0';
    }
    return total;
}

/* ---- Tests ------------------------------------------------------------- */

static void test_queued_reply(void)
{
    char buf[64];
    int reads;
    size_t n;

    q_setup();
    CHECK(!viper_scpi_output_pending(&q));
    q_send("*IDN?");
    CHECK(viper_scpi_output_pending(&q));
    CHECK_INT(viper_scpi_status_byte(&q), VIPER_SCPI_STB_MAV);

    n = q_read_all(buf, sizeof buf, 5, &reads);   /* "Acme,Q,1,2\n" = 11 bytes */
    CHECK_INT(n, 11);
    CHECK_INT(reads, 3);
    CHECK_STR(buf, "Acme,Q,1,2\n");
    CHECK(!viper_scpi_output_pending(&q));
    CHECK_INT(viper_scpi_status_byte(&q), 0);

    /* Nothing queued: a read returns nothing and reports the end. */
    {
        bool end = false;
        CHECK_INT(viper_scpi_output_read(&q, (uint8_t *)buf, sizeof buf, &end), 0);
        CHECK(end);
    }
}

static void test_mav_in_stb_query(void)
{
    char buf[64];
    int reads;

    q_setup();
    q_send("*OPC?;*STB?");   /* MAV is set by the time *STB? runs */
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "1;16\n");
}

static void test_query_interrupted(void)
{
    char buf[64];
    int reads;

    q_setup();
    q_send("*IDN?");
    q_send("*OPC?");                /* reply to *IDN? never read */
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "1\n");
    CHECK_INT(viper_scpi_error_pop(&q), VIPER_SCPI_RES_ERR_QUERY_INTERRUPTED);
    CHECK_INT(viper_scpi_error_count(&q), 0);

    /* Partly read, then a new message: still interrupted. */
    q_send("*IDN?");
    {
        bool end;
        (void)viper_scpi_output_read(&q, (uint8_t *)buf, 3, &end);
        CHECK(!end);
    }
    q_send("*OPC");                 /* not *CLS: that would empty the queue */
    CHECK(!viper_scpi_output_pending(&q));
    CHECK_INT(viper_scpi_error_pop(&q), -410);
}

static void test_empty_line_is_not_a_message(void)
{
    char buf[64];
    int reads;

    q_setup();
    viper_scpi_input_buffer(&q, "*OPC?\n\n\r\n", 9);
    viper_scpi_end_of_message(&q);
    CHECK_INT(viper_scpi_error_count(&q), 0);
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "1\n");
}

static void test_generated_block(void)
{
    static char big[1200];
    int reads;
    size_t n;
    bool ok = true;

    q_setup();
    q_send("DATA? 1000");
    CHECK_INT(viper_scpi_status_byte(&q), VIPER_SCPI_STB_MAV);
    n = q_read_all(big, sizeof big, 64, &reads);
    CHECK_INT(n, 6 + 1000 + 1);                 /* "#41000" + data + "\n" */
    CHECK(memcmp(big, "#41000", 6) == 0);
    for (size_t i = 0; i < 1000; i++) {
        ok = ok && (uint8_t)big[6 + i] == (uint8_t)i;
    }
    CHECK(ok);
    CHECK(big[n - 1] == '\n');
    CHECK(!viper_scpi_output_pending(&q));

    /* Text before and after the block, in order. */
    q_send("*OPC?;DATA? 5;*OPC?");
    n = q_read_all(big, sizeof big, 3, &reads);
    CHECK_INT(n, 2 + 3 + 5 + 3);
    CHECK(memcmp(big, "1;#15\x00\x01\x02\x03\x04;1\n", n) == 0);

    /* Empty block. */
    q_send("DATA? 0");
    n = q_read_all(big, sizeof big, 64, &reads);
    CHECK_INT(n, 4);
    CHECK(memcmp(big, "#10\n", 4) == 0);

    /* Larger than the output buffer many times over: generated as read. */
    q_send("DATA? MAX");
    {
        size_t total = 0;
        bool end = false;
        uint8_t chunk[512];
        while (!end) {
            total += viper_scpi_output_read(&q, chunk, sizeof chunk, &end);
        }
        CHECK_INT(total, 9 + 1000000 + 1);
    }
    CHECK_INT(viper_scpi_error_count(&q), 0);
}

static void test_second_block_is_an_error(void)
{
    char buf[64];
    int reads;

    q_setup();
    q_send("TWO?");
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK(memcmp(buf, "#13\x00\x01\x02\n", 7) == 0);
    CHECK_INT(viper_scpi_error_pop(&q), VIPER_SCPI_RES_ERR_QUERY);
}

static void test_output_overflow_drops_whole_reply(void)
{
    q_setup();
    q_send("BIG?");
    CHECK(!viper_scpi_output_pending(&q));      /* no truncated reply */
    CHECK_INT(viper_scpi_error_pop(&q), VIPER_SCPI_RES_ERR_OUT_OF_MEMORY);
    CHECK_INT(viper_scpi_error_count(&q), 0);
    CHECK_STR(viper_scpi_error_message(-321), "Out of memory");

    /* The next message is unaffected. */
    q_send("*OPC?");
    CHECK(viper_scpi_output_pending(&q));
}

static void test_device_clear(void)
{
    char buf[64];
    int reads;

    q_setup();
    q_send("*ESE 1;*OPC;BOGUS");           /* ESR OPC+CME, one error queued */
    q_send("*IDN?");                       /* reply left unread */
    viper_scpi_input_buffer(&q, "*SRE 3", 6); /* half a message */

    viper_scpi_device_clear(&q);
    CHECK(!viper_scpi_output_pending(&q));

    q_send("*SRE?");                       /* the half message is gone */
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "0\n");
    CHECK_INT(viper_scpi_error_count(&q), 1); /* -113 kept, no -410: cleared, not interrupted */
    CHECK_INT(viper_scpi_error_pop(&q), -113);
    q_send("*ESR?");                       /* status registers kept */
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "33\n");
}

static void test_output_discard(void)
{
    q_setup();
    q_send("DATA? 100");
    viper_scpi_output_discard(&q);
    CHECK(!viper_scpi_output_pending(&q));
    q_send("*OPC?");
    CHECK_INT(viper_scpi_error_count(&q), 0); /* discarded, so no -410 */
}

static void test_query_unterminated_text(void)
{
    q_setup();
    viper_scpi_error_push(&q, VIPER_SCPI_RES_ERR_QUERY_UNTERMINATED);
    CHECK_STR(viper_scpi_error_message(-420), "Query UNTERMINATED");
    CHECK_STR(viper_scpi_error_message(-410), "Query INTERRUPTED");
    q_send("*ESR?");
    {
        char buf[16];
        int reads;
        q_read_all(buf, sizeof buf, 16, &reads);
        CHECK_STR(buf, "4\n");             /* QYE */
    }
}

static void test_service_request_edges(void)
{
    char buf[64];
    int reads;

    q_setup();
    CHECK(!viper_scpi_take_service_request(&q));

    /* The condition is true before and after the second line and false in
     * its middle: each line is still one new request. */
    q_send("*ESE 1;*SRE 32;*OPC");
    CHECK(viper_scpi_take_service_request(&q));
    CHECK(!viper_scpi_take_service_request(&q));   /* taken once */
    q_send("*CLS;*ESE 1;*SRE 32;*OPC");
    CHECK(viper_scpi_take_service_request(&q));
    CHECK(!viper_scpi_take_service_request(&q));

    /* Still true, no transition: no new request. */
    q_send("*OPC");
    CHECK(!viper_scpi_take_service_request(&q));

    /* MAV: each reply is a new request once the previous was read. */
    q_send("*CLS;*SRE 16");
    CHECK(!viper_scpi_take_service_request(&q));
    q_send("*OPC?");
    CHECK(viper_scpi_take_service_request(&q));
    q_read_all(buf, sizeof buf, 64, &reads);
    q_send("*OPC?");
    CHECK(viper_scpi_take_service_request(&q));
    q_read_all(buf, sizeof buf, 64, &reads);

    /* Errors raise EAV outside any command too (e.g. -420 from a transport). */
    q_send("*SRE 4");
    CHECK(!viper_scpi_take_service_request(&q));
    viper_scpi_error_push(&q, VIPER_SCPI_RES_ERR_QUERY_UNTERMINATED);
    CHECK(viper_scpi_take_service_request(&q));

    /* User events through viper_scpi_event_set(). */
    q_send("*CLS;*ESE 64;*SRE 32");
    CHECK(!viper_scpi_take_service_request(&q));
    viper_scpi_event_set(&q, VIPER_SCPI_ESR_URQ);
    CHECK(viper_scpi_take_service_request(&q));
}

static void test_trigger_hook(void)
{
    q_setup();
    q_send("*TRG;*trg");
    CHECK_INT(s_triggers, 2);
    CHECK_INT(viper_scpi_error_count(&q), 0);
    q_send("*TRG 1");
    CHECK_INT(viper_scpi_error_pop(&q), -108);
    CHECK_INT(s_triggers, 2);
}

/* ---- Stream model: generated blocks go straight to write ----------------- */

static void test_generated_block_stream_model(void)
{
    const char *out;
    bool ok = true;

    fx_setup();
    viper_scpi_result_block_fill(&g_ctx, 200, fill_pattern, NULL);
    out = fx_out();
    CHECK(memcmp(out, "#3200", 5) == 0);
    for (size_t i = 0; i < 200 && ok; i++) {
        /* fx_out() is NUL terminated, so a 0 byte ends strcmp-style views;
         * compare bytes directly instead. */
        ok = (uint8_t)out[5 + i] == (uint8_t)i;
    }
    CHECK(ok);
    CHECK(!viper_scpi_output_pending(&g_ctx));     /* nothing queued */
}

static void test_truncated_block_at_eom(void)
{
    char buf[64];
    int reads;

    q_setup();
    q_send("*IDN?");
    viper_scpi_input_buffer(&q, "DATA #15ab", 10);   /* EOM 3 bytes short */
    viper_scpi_end_of_message(&q);
    CHECK_INT(viper_scpi_error_pop(&q), -410);       /* it was still a message */
    CHECK_INT(viper_scpi_error_pop(&q), -161);
    CHECK(!viper_scpi_output_pending(&q));           /* nothing ran */
    q_send("*OPC?");                                 /* next message unaffected */
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "1\n");
    CHECK_INT(viper_scpi_error_count(&q), 0);
}

static void test_input_discard_keeps_reply(void)
{
    char buf[64];
    int reads;

    q_setup();
    q_send("*IDN?");
    viper_scpi_input_buffer(&q, "*RST;DATA #19abc", 16);  /* half a message */
    viper_scpi_input_discard(&q);
    CHECK(viper_scpi_output_pending(&q));                /* reply survives */
    CHECK_INT(viper_scpi_error_count(&q), 0);            /* no -410: no message */
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "Acme,Q,1,2\n");

    /* The half message is gone, including its block state: the next bytes
     * start a fresh message rather than being taken as block data. */
    q_send("*OPC?");
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "1\n");
    CHECK_INT(viper_scpi_error_count(&q), 0);

    /* Quote state is reset too. */
    viper_scpi_input_buffer(&q, "*IDN? \"unterminated", 19);
    viper_scpi_input_discard(&q);
    q_send("*OPC?");
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "1\n");

    /* Discarding with nothing buffered is harmless. */
    viper_scpi_input_discard(&q);
    CHECK(!viper_scpi_output_pending(&q));
    CHECK_INT(viper_scpi_error_count(&q), 0);
}

static void test_serial_poll_rqs(void)
{
    char buf[64];
    int reads;

    q_setup();
    /* No request: bit 6 clear in the poll, nothing pending. */
    CHECK_INT(viper_scpi_serial_poll(&q), 0);

    /* MAV-driven request. The condition alone is not RQS: only a request
     * the transport took (and so signalled) is. */
    q_send("*SRE 16;*OPC?");
    CHECK_INT(viper_scpi_serial_poll(&q), VIPER_SCPI_STB_MAV);
    q_read_all(buf, sizeof buf, 64, &reads);
    q_send("*OPC?");
    CHECK(viper_scpi_take_service_request(&q));
    CHECK_INT(viper_scpi_serial_poll(&q), VIPER_SCPI_STB_MAV | VIPER_SCPI_STB_RQS);
    CHECK_INT(viper_scpi_serial_poll(&q), VIPER_SCPI_STB_MAV);     /* cleared */

    /* *STB? reports MSS and clears nothing. */
    q_read_all(buf, sizeof buf, 64, &reads);
    q_send("*SRE 32;*ESE 1;*OPC");
    CHECK(viper_scpi_take_service_request(&q));
    q_send("*STB?");
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "96\n");                                      /* ESB + MSS */
    q_send("*STB?");
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "96\n");
    CHECK_INT(viper_scpi_serial_poll(&q), VIPER_SCPI_STB_ESB | VIPER_SCPI_STB_RQS);
    CHECK_INT(viper_scpi_serial_poll(&q), VIPER_SCPI_STB_ESB);

    /* rqs_delivered() clears it, for SRQ messages carrying the byte. */
    q_send("*CLS;*ESE 1;*OPC");
    CHECK(viper_scpi_take_service_request(&q));
    viper_scpi_rqs_delivered(&q);
    CHECK_INT(viper_scpi_serial_poll(&q), VIPER_SCPI_STB_ESB);

    /* A new edge sets it again. */
    q_send("*CLS;*ESE 1;*OPC");
    CHECK(viper_scpi_take_service_request(&q));
    CHECK_INT(viper_scpi_serial_poll(&q), VIPER_SCPI_STB_ESB | VIPER_SCPI_STB_RQS);

    /* A request whose reason vanishes before the poll is withdrawn. */
    q_send("*CLS;*ESE 1;*OPC");
    CHECK(viper_scpi_take_service_request(&q));
    q_send("*CLS");
    CHECK_INT(viper_scpi_serial_poll(&q), 0);
}

static void test_newline_inside_string(void)
{
    char buf[64];
    int reads;

    /* Message-exchange model: LF and CR inside quotes are string data. */
    q_setup();
    q_send("STR \"a\nb\r\nc\"");
    CHECK_INT(viper_scpi_error_count(&q), 0);
    CHECK_STR(s_str, "a\nb\r\nc");
    q_send("STR 'x\ny';STR?");
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "\"x\ny\"\n");

    /* Outside quotes LF still ends a program message. */
    q_send("STR \"one\"\nSTR?");
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "\"one\"\n");
    CHECK_INT(viper_scpi_error_count(&q), 0);

    /* An unterminated quote runs to EOM and is one syntax error. */
    q_send("STR \"abc\n*RST");
    CHECK_INT(viper_scpi_error_pop(&q), -102);
    CHECK_INT(viper_scpi_error_count(&q), 0);
    CHECK_STR(s_str, "one");                 /* not executed */

    /* Stream model (fixture): LF stays a terminator even inside quotes. */
    fx_setup();
    fx_send("NAME \"a\nb\"");
    CHECK_INT(viper_scpi_error_pop(&g_ctx), -102);
    CHECK_INT(viper_scpi_error_pop(&g_ctx), -102);
    CHECK_STR(g_name, "");
}

static void test_lone_hash_at_eom(void)
{
    char buf[64];
    int reads;

    /* 5.1: the message ends right after a block's '#'. */
    q_setup();
    q_send("STR 'keep'");
    q_send("STR #");
    CHECK_INT(viper_scpi_error_pop(&q), -161);
    CHECK_STR(s_str, "keep");                        /* callback not called */
    CHECK_INT(viper_scpi_error_count(&q), 0);
    q_send("*OPC?");                                 /* next message unaffected */
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "1\n");

    /* A queued reply is handled as for any other new message. */
    q_send("*IDN?");
    q_send("STR #");
    CHECK_INT(viper_scpi_error_pop(&q), -410);
    CHECK_INT(viper_scpi_error_pop(&q), -161);
    CHECK(!viper_scpi_output_pending(&q));

    /* Earlier commands of the message do not run either (as in 1.2). */
    q_send("STR 'a';STR #");
    CHECK_INT(viper_scpi_error_pop(&q), -161);
    CHECK_STR(s_str, "keep");

    /* '#' followed by a separator: only that command fails. */
    q_send("STR #;STR 'b'");
    CHECK_INT(viper_scpi_error_pop(&q), -161);
    CHECK_STR(s_str, "b");

    /* Unchanged: complete blocks, #0, '#' inside a string. */
    q_send("STR '#'");
    CHECK_STR(s_str, "#");
    q_send("DATA #0abc");                           /* complete indefinite block */
    CHECK_INT(viper_scpi_error_pop(&q), -104);      /* DATA wants a number */
    CHECK_INT(viper_scpi_error_count(&q), 0);
}

/* A line of white space is not a message: it does not interrupt a reply. */
static void test_blank_line_keeps_reply(void)
{
    char buf[64];
    int reads;

    q_setup();
    q_send("*OPC?");
    q_send(" \t\r");
    CHECK_INT(viper_scpi_error_count(&q), 0);
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "1\n");
}

/* An indefinite block ends at NL^END: with EOM framing a bare LF is data. */
static void test_indefinite_block_keeps_lf(void)
{
    char buf[64];
    int reads;

    q_setup();
    q_send("STR #0a\nb;*OPC?\n");
    CHECK_INT(viper_scpi_error_pop(&q), -104);   /* STR wants a string... */
    CHECK_INT(viper_scpi_error_count(&q), 0);    /* ...and nothing else ran */
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "");
}

/* IEEE 488.2 7.7.6.2: an indefinite block ends at NL^END; that NL
 * terminates the message and is not block data. LFs before it are. */
static void test_indefinite_block_ends_at_nl_end(void)
{
    char buf[64];
    int reads;

    q_setup();
    q_send("BLKL? #0abc\n");
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "3\n");
    q_send("BLKL? #0a\nb\n");
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "3\n");
    q_send("BLKL? #0abc");                      /* END on the last data byte */
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "3\n");
    q_send("BLKL? #0\n");
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "0\n");
    CHECK_INT(viper_scpi_error_count(&q), 0);
}

/* A query that clears what it reports takes it only with a reply that is
 * delivered: a -321 later in the same message leaves it all for the next
 * read, and so does a device clear. */
static void test_clearing_queries_keep_data_for_dropped_reply(void)
{
    char buf[64];
    int reads;

    q_setup();
    viper_scpi_error_push(&q, -222);                 /* ESR EXE */
    viper_scpi_status_condition(&q, VIPER_SCPI_STATUS_QUES, 1, 1);
    q_send("SYST:ERR?;*ESR?;:STAT:QUES?;:BIG?");       /* the reply overflows */
    CHECK(!viper_scpi_output_pending(&q));
    CHECK_INT(viper_scpi_error_count(&q), 2);
    CHECK_INT(viper_scpi_error_pop(&q), -222);
    CHECK_INT(viper_scpi_error_pop(&q), -321);
    q_send("*ESR?;STAT:QUES?");
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "24;1\n");                       /* EXE, and DDE of the -321 */
    q_send("*ESR?;STAT:QUES?");
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "0;0\n");

    /* Delivered: several entries in one message, each reported once, and the
     * count and EAV follow at once. */
    viper_scpi_error_push(&q, -222);
    viper_scpi_error_push(&q, -224);
    q_send("SYST:ERR?;:SYST:ERR:COUN?;*STB?;:SYST:ERR?");
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "-222,\"Data out of range\";1;20;-224,\"Illegal parameter value\"\n");
    CHECK_INT(viper_scpi_error_count(&q), 0);

    /* The application pops past the reported entries; they stay reported. */
    viper_scpi_error_push(&q, -200);
    viper_scpi_error_push(&q, -222);
    viper_scpi_error_push(&q, -224);
    q_send("SYST:ERR?;:POP?;:SYST:ERR:COUN?;:BIG?");    /* dropped: -200 stays */
    CHECK_INT(viper_scpi_error_count(&q), 3);
    CHECK_INT(viper_scpi_error_pop(&q), -200);
    CHECK_INT(viper_scpi_error_pop(&q), -224);
    CHECK_INT(viper_scpi_error_pop(&q), -321);
    viper_scpi_error_push(&q, -200);
    viper_scpi_error_push(&q, -222);
    q_send("SYST:ERR?;:POP?");
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "-200,\"Execution error\";-222\n");
    CHECK_INT(viper_scpi_error_count(&q), 0);

    /* *CLS after the query: cleared for good, also if the reply is dropped. */
    viper_scpi_event_set(&q, VIPER_SCPI_ESR_OPC);
    q_send("*ESR?;*CLS;BIG?");
    CHECK_INT(viper_scpi_error_pop(&q), -321);
    q_send("*ESR?");
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "8\n");                          /* only the -321's DDE */

    /* A device clear drops the reply of a suspended message: the error it
     * reported stays queued. */
    viper_scpi_error_push(&q, -222);
    viper_scpi_op_begin(&q);
    q_send("SYST:ERR?;*WAI;*OPC?");
    viper_scpi_device_clear(&q);
    viper_scpi_op_end(&q);
    CHECK_INT(viper_scpi_error_count(&q), 1);
    CHECK_INT(viper_scpi_error_pop(&q), -222);
}

/* A full queue overwrites its newest entry with -350, also one already
 * reported in the running message: -350 stays. */
static void test_overflow_over_reported_entry(void)
{
    char buf[64];
    int reads;

    q_setup();
    for (int i = 0; i < (VIPER_SCPI_ERROR_QUEUE_SIZE); i++) {
        viper_scpi_error_push(&q, -200 - i);
    }
    viper_scpi_op_begin(&q);
    q_send("SYST:ERR?;*WAI");
    viper_scpi_error_push(&q, -100);                 /* queue still full */
    viper_scpi_op_end(&q);
    viper_scpi_poll(&q);
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "-200,\"Execution error\"\n");
    CHECK_INT(viper_scpi_error_count(&q), (VIPER_SCPI_ERROR_QUEUE_SIZE) - 1);
    for (int i = 1; i < (VIPER_SCPI_ERROR_QUEUE_SIZE) - 1; i++) {
        CHECK_INT(viper_scpi_error_pop(&q), -200 - i);
    }
    CHECK_INT(viper_scpi_error_pop(&q), -350);
}

/* A serial poll taken while a callback runs does not report MAV for the
 * reply being produced: it cannot be read yet. *STB? does. */
static void test_serial_poll_while_running(void)
{
    char buf[64];
    int reads;

    q_setup();
    q_send("SPOLl?");
    CHECK_INT(s_poll & VIPER_SCPI_STB_MAV, 0);
    CHECK_INT(viper_scpi_status_byte(&q) & VIPER_SCPI_STB_MAV, VIPER_SCPI_STB_MAV);
    q_read_all(buf, sizeof buf, 64, &reads);
    q_send("*OPC?;*STB?");
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "1;16\n");
}

/* A command callback that clears the device ends the message: the rest does
 * not run, and nothing of the reply -- also what the callback writes after
 * the clear -- is readable. */
static void test_device_clear_from_callback(void)
{
    char buf[64];
    int reads;

    q_setup();
    s_clear_calls = 0;
    viper_scpi_error_push(&q, -222);
    q_send("*OPC?;SYST:ERR?;:CLEar?;CLEar?;*OPC?");
    CHECK_INT(s_clear_calls, 1);
    CHECK(!viper_scpi_output_pending(&q));
    CHECK_INT(viper_scpi_error_count(&q), 1);        /* its reply was dropped */
    q_send("*OPC?");
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "1\n");
    CHECK_INT(viper_scpi_error_pop(&q), -222);
}

/* A '#' header ends at white space: "#1\r5..." is no block, while only
 * white space up to the end still ends the message inside the header. */
static void test_block_header_white_space(void)
{
    char buf[64];
    int reads;

    q_setup();
    q_send("BLKL? #1\r5abcde");
    CHECK(!viper_scpi_output_pending(&q));
    CHECK_INT(viper_scpi_error_pop(&q), VIPER_SCPI_RES_ERR_INVALID_BLOCK);
    viper_scpi_input_buffer(&q, "BLKL? #1\0" "5abcde", 15);
    viper_scpi_end_of_message(&q);
    CHECK_INT(viper_scpi_error_pop(&q), VIPER_SCPI_RES_ERR_INVALID_BLOCK);
    q_send("*OPC?;BLKL? #1\r\n");                  /* cut short: nothing runs */
    CHECK(!viper_scpi_output_pending(&q));
    CHECK_INT(viper_scpi_error_pop(&q), VIPER_SCPI_RES_ERR_INVALID_BLOCK);
    CHECK_INT(viper_scpi_error_count(&q), 0);
    q_send("BLKL? #15abcde");
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "5\n");
}

/* A block must start a parameter, and expression data must be closed. */
static void test_parameter_framing(void)
{
    char buf[64];
    int reads;

    q_setup();
    q_send("BLKL? a #13x,y");                        /* no ',' before the block */
    CHECK_INT(viper_scpi_error_pop(&q), VIPER_SCPI_RES_ERR_SYNTAX);
    q_send("STR (@1,2;*OPC?");                       /* unclosed expression */
    q_read_all(buf, sizeof buf, 64, &reads);
    CHECK_STR(buf, "1\n");
    CHECK_INT(viper_scpi_error_pop(&q), VIPER_SCPI_RES_ERR_SYNTAX);
    CHECK_INT(viper_scpi_error_count(&q), 0);
}

int main(void)
{
    test_queued_reply();
    test_mav_in_stb_query();
    test_query_interrupted();
    test_empty_line_is_not_a_message();
    test_generated_block();
    test_second_block_is_an_error();
    test_output_overflow_drops_whole_reply();
    test_device_clear();
    test_output_discard();
    test_query_unterminated_text();
    test_service_request_edges();
    test_trigger_hook();
    test_generated_block_stream_model();
    test_truncated_block_at_eom();
    test_input_discard_keeps_reply();
    test_serial_poll_rqs();
    test_newline_inside_string();
    test_lone_hash_at_eom();
    test_blank_line_keeps_reply();
    test_indefinite_block_keeps_lf();
    test_indefinite_block_ends_at_nl_end();
    test_clearing_queries_keep_data_for_dropped_reply();
    test_overflow_over_reported_entry();
    test_serial_poll_while_running();
    test_device_clear_from_callback();
    test_block_header_white_space();
    test_parameter_framing();
    return test_summary("test_message");
}
