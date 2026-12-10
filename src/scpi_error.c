/* SCPI error queue, status byte helpers and the built-in SYSTem subtree. */
#include "scpi_internal.h"

/* Sorted by code, descending, and grouped by class. Searched linearly: at
 * this size a search is not worth the code; the instrument's own texts are a
 * separate table (viper_scpi_config_t.error_texts). */
static const struct {
    viper_scpi_result_t code;
    const char *text;
} builtin_texts[] = {
    { 0, "No error" },
    { VIPER_SCPI_RES_ERR_UNKNOWN_CMD, "Command error" },
    { VIPER_SCPI_RES_ERR_SYNTAX, "Syntax error" },
    { VIPER_SCPI_RES_ERR_DATA_TYPE, "Data type error" },
    { VIPER_SCPI_RES_ERR_PARAM_NOT_ALLOWED, "Parameter not allowed" },
    { VIPER_SCPI_RES_ERR_MISSING_PARAM, "Missing parameter" },
    { VIPER_SCPI_RES_ERR_MNEMONIC_TOO_LONG, "Program mnemonic too long" },
    { VIPER_SCPI_RES_ERR_UNDEFINED_HEADER, "Undefined header" },
    { VIPER_SCPI_RES_ERR_SUFFIX_RANGE, "Header suffix out of range" },
    { VIPER_SCPI_RES_ERR_INVALID_SUFFIX, "Invalid suffix" },
    { VIPER_SCPI_RES_ERR_BLOCK_DATA, "Block data error" },
    { VIPER_SCPI_RES_ERR_INVALID_BLOCK, "Invalid block data" },
    { VIPER_SCPI_RES_ERR_EXECUTION, "Execution error" },
    { VIPER_SCPI_RES_ERR_PARAM_INVALID, "Parameter error" },
    { VIPER_SCPI_RES_ERR_OUT_OF_RANGE, "Data out of range" },
    { VIPER_SCPI_RES_ERR_ILLEGAL_VALUE, "Illegal parameter value" },
    { VIPER_SCPI_RES_ERR_OUT_OF_MEMORY, "Out of memory" },
    { VIPER_SCPI_RES_ERR_QUEUE_OVERFLOW, "Queue overflow" },
    { VIPER_SCPI_RES_ERR_INPUT_OVERRUN, "Input buffer overrun" },
    { VIPER_SCPI_RES_ERR_QUERY, "Query error" },
    { VIPER_SCPI_RES_ERR_QUERY_INTERRUPTED, "Query INTERRUPTED" },
    { VIPER_SCPI_RES_ERR_QUERY_UNTERMINATED, "Query UNTERMINATED" },
    { VIPER_SCPI_RES_ERR_QUERY_INDEFINITE, "Query UNTERMINATED after indefinite response" },
    /* SCPI-99 21.8: the event classes, as their ESR bits name them. */
    { -500, "Power on" },
    { -600, "User request" },
    { -700, "Request control" },
    { -800, "Operation complete" },
};

const char *viper_scpi_error_message(viper_scpi_result_t code)
{
    for (size_t i = 0; i < sizeof builtin_texts / sizeof builtin_texts[0]; i++) {
        if (builtin_texts[i].code == code) {
            return builtin_texts[i].text;
        }
    }
    return "Device-specific error";
}

const char *viper_scpi_error_text(const viper_scpi_context_t *ctx, viper_scpi_result_t code)
{
    for (const viper_scpi_error_text_t *t = ctx->cfg->error_texts; t != NULL && t->text != NULL;
         t++) {
        if (t->code == code) {
            return t->text;
        }
    }
    return viper_scpi_error_message(code);
}

void viper_scpi_event_set(viper_scpi_context_t *ctx, uint8_t mask)
{
    ctx->esr = (uint8_t)(ctx->esr | mask);
    viper_scpi_srq_update(ctx);
}

static uint8_t esr_bit_for(viper_scpi_result_t code)
{
    if (code <= -100 && code >= -199) {
        return VIPER_SCPI_ESR_CME;
    }
    if (code <= -200 && code >= -299) {
        return VIPER_SCPI_ESR_EXE;
    }
    if (code <= -300 && code >= -399) {
        return VIPER_SCPI_ESR_DDE;
    }
    if (code <= -400 && code >= -499) {
        return VIPER_SCPI_ESR_QYE;
    }
    /* SCPI-99 21.8: the event classes that report an ESR event. */
    if (code <= -500 && code >= -599) {
        return VIPER_SCPI_ESR_PON;
    }
    if (code <= -600 && code >= -699) {
        return VIPER_SCPI_ESR_URQ;
    }
    if (code <= -700 && code >= -799) {
        return VIPER_SCPI_ESR_RQC;
    }
    if (code <= -800 && code >= -899) {
        return VIPER_SCPI_ESR_OPC;
    }
    return code > 0 ? VIPER_SCPI_ESR_DDE : 0;
}

/* Slot of the @p i-th oldest entry (i < VIPER_SCPI_ERROR_QUEUE_SIZE): a
 * subtraction, not '%', which would link a divide helper on Cortex-M0 for
 * a queue size that is not a power of two. */
static size_t err_slot(const viper_scpi_context_t *ctx, size_t i)
{
    size_t slot = (size_t)ctx->err_head + i;

    return (slot >= (VIPER_SCPI_ERROR_QUEUE_SIZE)) ? slot - (VIPER_SCPI_ERROR_QUEUE_SIZE) : slot;
}

void viper_scpi_error_push_info(viper_scpi_context_t *ctx, viper_scpi_result_t code,
                                const char *info)
{
    if (code == 0) {
        return;
    }
    ctx->esr = (uint8_t)(ctx->esr | esr_bit_for(code)); /* SRQ: updated below */

    if (ctx->err_count >= (VIPER_SCPI_ERROR_QUEUE_SIZE)) {
        /* Queue full: the newest entry becomes "Queue overflow" -- one that
         * SYSTem:ERRor? reported already, too: -350 stays. */
        size_t last = err_slot(ctx, (size_t)ctx->err_count - 1u);
        if (ctx->err_taken == ctx->err_count) {
            ctx->err_taken--;
        }
        ctx->err_queue[last] = VIPER_SCPI_RES_ERR_QUEUE_OVERFLOW;
        ctx->err_info[last] = NULL;
        ctx->esr = (uint8_t)(ctx->esr | VIPER_SCPI_ESR_DDE); /* -350 is a -3xx error */
    } else {
        size_t slot = err_slot(ctx, ctx->err_count);
        ctx->err_queue[slot] = code;
        ctx->err_info[slot] = info;
        ctx->err_count++;
    }
    viper_scpi_srq_update(ctx); /* EAV, and ESB through the ESR bit */
}

void viper_scpi_error_push(viper_scpi_context_t *ctx, viper_scpi_result_t code)
{
    viper_scpi_error_push_info(ctx, code, NULL);
}

viper_scpi_result_t viper_scpi_fail(viper_scpi_context_t *ctx, viper_scpi_result_t code,
                                    const char *detail)
{
    if (ctx->fail_from == 0) {
        ctx->fail_from = (uint16_t)(ctx->err_count + 1u);
    }
    viper_scpi_error_push_info(ctx, code, detail);
    return code;
}

void viper_scpi_queue_result(viper_scpi_context_t *ctx, viper_scpi_result_t res)
{
    if (res == VIPER_SCPI_RES_OK) {
        return;
    }
    if (ctx->fail_from != 0) {
        /* Not again if viper_scpi_fail() queued it during this call. */
        for (size_t i = (size_t)ctx->fail_from - 1u; i < ctx->err_count; i++) {
            if (ctx->err_queue[err_slot(ctx, i)] == res) {
                return;
            }
        }
    }
    viper_scpi_error_push(ctx, res);
}

viper_scpi_result_t viper_scpi_error_pop_info(viper_scpi_context_t *ctx, const char **info)
{
    size_t taken = ctx->err_taken;
    size_t slot = err_slot(ctx, taken); /* the oldest entry not reported yet */
    viper_scpi_result_t code = 0;
    const char *detail = NULL;

    if (taken < ctx->err_count) {
        code = ctx->err_queue[slot];
        detail = ctx->err_info[slot];
        /* The reported entries before it move up one slot, into its place. */
        while (slot != ctx->err_head) {
            size_t from = (slot == 0 ? (size_t)(VIPER_SCPI_ERROR_QUEUE_SIZE) : slot) - 1u;
            ctx->err_queue[slot] = ctx->err_queue[from];
            ctx->err_info[slot] = ctx->err_info[from];
            slot = from;
        }
        ctx->err_head = (uint8_t)err_slot(ctx, 1);
        ctx->err_count--;
        if (ctx->fail_from > taken + 1u) {
            /* A callback's viper_scpi_fail() entries (from index fail_from - 1)
             * came after the removed one: they moved down one place. */
            ctx->fail_from--;
        }
        viper_scpi_srq_update(ctx); /* EAV may fall */
    }
    if (info != NULL) {
        *info = detail;
    }
    return code;
}

viper_scpi_result_t viper_scpi_error_pop(viper_scpi_context_t *ctx)
{
    return viper_scpi_error_pop_info(ctx, NULL);
}

size_t viper_scpi_error_count(const viper_scpi_context_t *ctx)
{
    return (size_t)ctx->err_count - ctx->err_taken;
}

void viper_scpi_error_clear(viper_scpi_context_t *ctx)
{
    ctx->err_head = 0;
    ctx->err_count = 0;
    ctx->err_taken = 0;
    viper_scpi_srq_update(ctx); /* EAV falls */
}

void viper_scpi_reply_done(viper_scpi_context_t *ctx, bool delivered)
{
    if (delivered) {
        /* The reported entries go. They were queued before any running
         * callback's viper_scpi_fail() entries, which move down with them. */
        ctx->err_head = (uint8_t)err_slot(ctx, ctx->err_taken);
        ctx->err_count = (uint8_t)(ctx->err_count - ctx->err_taken);
        if (ctx->fail_from != 0) {
            ctx->fail_from = (uint16_t)(ctx->fail_from - ctx->err_taken);
        }
    } else {
        ctx->esr = (uint8_t)(ctx->esr | ctx->esr_taken);
        ctx->status[0].event = (uint16_t)(ctx->status[0].event | ctx->event_taken[0]);
        ctx->status[1].event = (uint16_t)(ctx->status[1].event | ctx->event_taken[1]);
    }
    ctx->err_taken = 0;
    ctx->esr_taken = 0;
    ctx->event_taken[0] = 0;
    ctx->event_taken[1] = 0;
}

uint8_t viper_scpi_stb(const viper_scpi_context_t *ctx, bool mav)
{
    uint8_t stb = 0;

    if (ctx->err_count > ctx->err_taken) {
        stb |= VIPER_SCPI_STB_EAV;
    }
    if (mav) {
        stb |= VIPER_SCPI_STB_MAV;
    }
    if ((ctx->esr & ctx->ese) != 0) {
        stb |= VIPER_SCPI_STB_ESB;
    }
    if ((ctx->status[VIPER_SCPI_STATUS_QUES].event &
         ctx->status[VIPER_SCPI_STATUS_QUES].enable) != 0) {
        stb |= VIPER_SCPI_STB_QUES;
    }
    if ((ctx->status[VIPER_SCPI_STATUS_OPER].event &
         ctx->status[VIPER_SCPI_STATUS_OPER].enable) != 0) {
        stb |= VIPER_SCPI_STB_OPER;
    }
    if ((stb & ctx->sre & ~VIPER_SCPI_STB_MSS) != 0) {
        stb |= VIPER_SCPI_STB_MSS;
    }
    return stb;
}

/* MAV: a complete reply waits to be read. One still being produced cannot
 * be read yet (only *STB? itself reports it, as IEEE 488.2 sees the output
 * queue): it must not raise a request, or show in a serial poll, that a
 * later *WAI or -321 would leave unanswerable. */
uint8_t viper_scpi_status_byte(const viper_scpi_context_t *ctx)
{
    return viper_scpi_stb(ctx, viper_scpi_output_pending(ctx));
}

void viper_scpi_srq_update(viper_scpi_context_t *ctx)
{
    uint8_t stb;
    bool now;

    if ((ctx->sre & ~VIPER_SCPI_STB_MSS) == 0) {
        /* No service request enabled (the default): the result of the full
         * evaluation below, without computing the status byte. */
        ctx->srq_prev = 0;
        ctx->srq_new = 0;
        ctx->rqs = 0;
        return;
    }
    stb = viper_scpi_status_byte(ctx);
    now = (stb & ctx->sre & ~VIPER_SCPI_STB_MSS) != 0;
    if (now && ctx->srq_prev == 0) {
        ctx->srq_new = 1;
    }
    if (!now) {
        /* The reason for the request is gone before anyone polled: the
         * device stops requesting service (IEEE 488.1 SRQS -> NPRS), and a
         * request not yet taken is no longer reported. */
        ctx->rqs = 0;
        ctx->srq_new = 0;
    }
    ctx->srq_prev = now ? 1u : 0u;
}

bool viper_scpi_take_service_request(viper_scpi_context_t *ctx)
{
    bool taken;

    viper_scpi_srq_update(ctx);
    taken = ctx->srq_new != 0;
    ctx->srq_new = 0;
    if (taken) {
        ctx->rqs = 1;
    }
    return taken;
}

uint8_t viper_scpi_serial_poll(viper_scpi_context_t *ctx)
{
    uint8_t stb;

    viper_scpi_srq_update(ctx);
    stb = (uint8_t)(viper_scpi_status_byte(ctx) & ~VIPER_SCPI_STB_MSS);
    if (ctx->rqs) {
        stb |= VIPER_SCPI_STB_RQS;
    }
    ctx->rqs = 0;
    return stb;
}

void viper_scpi_rqs_delivered(viper_scpi_context_t *ctx)
{
    ctx->rqs = 0;
}

/* ---- Built-in SYSTem subtree ------------------------------------------------- */

static viper_scpi_result_t cmd_syst_err_next(viper_scpi_context_t *ctx)
{
    viper_scpi_result_t code;
    const char *info;
    bool any;
    size_t slot;
    viper_scpi_result_t res = viper_scpi_expect(ctx, VIPER_SCPI_NO_FORM, 0);

    if (res != VIPER_SCPI_RES_OK) {
        return res;
    }
    /* The oldest entry not reported yet. It is removed once the reply is
     * complete (viper_scpi_reply_done()): a reply dropped later, by a -321
     * of a following query, leaves it for the next read. */
    any = ctx->err_taken < ctx->err_count;
    slot = err_slot(ctx, ctx->err_taken);
    code = any ? ctx->err_queue[slot] : VIPER_SCPI_RES_OK;
    info = any ? ctx->err_info[slot] : NULL;
    viper_scpi_result_int(ctx, code);
    viper_scpi_result_string_pair(ctx, viper_scpi_error_text(ctx, code), info);
    if (any && viper_scpi_reply_ok(ctx)) {
        ctx->err_taken++;
        viper_scpi_srq_update(ctx); /* EAV may fall */
    }
    return VIPER_SCPI_RES_OK;
}

static viper_scpi_result_t cmd_syst_err_count(viper_scpi_context_t *ctx)
{
    viper_scpi_result_t res = viper_scpi_expect(ctx, VIPER_SCPI_NO_FORM, 0);

    if (res != VIPER_SCPI_RES_OK) {
        return res;
    }
    viper_scpi_result_int(ctx, (int32_t)viper_scpi_error_count(ctx));
    return VIPER_SCPI_RES_OK;
}

static viper_scpi_result_t cmd_syst_version(viper_scpi_context_t *ctx)
{
    viper_scpi_result_t res = viper_scpi_expect(ctx, VIPER_SCPI_NO_FORM, 0);

    if (res != VIPER_SCPI_RES_OK) {
        return res;
    }
    viper_scpi_result_text(ctx, "1999.0");
    return VIPER_SCPI_RES_OK;
}

static const viper_scpi_node_t syst_err_children[] = {
    { "NEXT", cmd_syst_err_next, NULL },
    { "COUNt", cmd_syst_err_count, NULL },
    VIPER_SCPI_NODE_END
};

static const viper_scpi_node_t syst_children[] = {
    { "ERRor", cmd_syst_err_next, syst_err_children },
    { "VERSion", cmd_syst_version, NULL },
    VIPER_SCPI_NODE_END
};

const viper_scpi_node_t viper_scpi_builtin_root[] = {
    { "SYSTem", NULL, syst_children },
    { "STATus", NULL, viper_scpi_status_children },
    VIPER_SCPI_NODE_END
};
