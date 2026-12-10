/* Numbers with SCPI units and multiplier prefixes. */
#include "test_util.h"

static int err(void)
{
    return viper_scpi_error_pop(&g_ctx);
}

/* Sends "<cmd> <value>" and returns the parsed number (g_num). */
static double set(const char *cmd, const char *value)
{
    char line[64];

    g_num = -12345.0;
    (void)snprintf(line, sizeof line, "%s %s", cmd, value);
    fx_send(line);
    return g_num;
}

static void test_hertz(void)
{
    fx_setup();
    CHECK_NEAR(set("FREQ", "1.5KHZ"), 1500.0);
    CHECK_NEAR(set("FREQ", "10MHZ"), 1e7);         /* MHZ is mega */
    CHECK_NEAR(set("FREQ", "5mhz"), 5e6);
    CHECK_NEAR(set("FREQ", "1GHZ"), 1e9);
    CHECK_NEAR(set("FREQ", "2THZ"), 2e12);
    CHECK_NEAR(set("FREQ", "1MAHZ"), 1e6);
    CHECK_NEAR(set("FREQ", "1EXHZ"), 1e18);
    CHECK_NEAR(set("FREQ", "1PEHZ"), 1e15);
    CHECK_NEAR(set("FREQ", "3UHZ"), 3e-6);
    CHECK_NEAR(set("FREQ", "4NHZ"), 4e-9);
    CHECK_NEAR(set("FREQ", "5PHZ"), 5e-12);
    CHECK_NEAR(set("FREQ", "6FHZ"), 6e-15);
    CHECK_NEAR(set("FREQ", "7AHZ"), 7e-18);
    CHECK_NEAR(set("FREQ", "100HZ"), 100.0);
    CHECK_NEAR(set("FREQ", "100 hz"), 100.0);
    CHECK_NEAR(set("FREQ", "-2KHZ"), -2000.0);
    CHECK_NEAR(set("FREQ", "+2KHZ"), 2000.0);
    CHECK_NEAR(set("FREQ", "1.KHZ"), 1000.0);
    CHECK_NEAR(set("FREQ", ".5KHZ"), 500.0);
    CHECK_NEAR(set("FREQ", "2.5E3HZ"), 2500.0);
    CHECK_NEAR(set("FREQ", "1E+3 KHZ"), 1e6);
    CHECK_NEAR(set("FREQ", "1e-3MHZ"), 1e3);
    CHECK_INT(viper_scpi_error_count(&g_ctx), 0);
}

static void test_bare_numbers_allowed(void)
{
    fx_setup();
    CHECK_NEAR(set("FREQ", "100"), 100.0);
    CHECK_NEAR(set("FREQ", "1E3"), 1000.0);       /* exponent, not a unit */
    CHECK_NEAR(set("FREQ", "-1.5E-2"), -0.015);
    CHECK_INT(viper_scpi_error_count(&g_ctx), 0);
    fx_clear();
    fx_send("FREQ 2KHZ;FREQ?");
    CHECK_STR(fx_out(), "2000\n");
}

static void test_ohm_amp_farad(void)
{
    fx_setup();
    CHECK_NEAR(set("RES", "1MOHM"), 1e6);          /* MOHM is mega */
    CHECK_NEAR(set("RES", "5 mohm"), 5e6);
    CHECK_NEAR(set("RES", "1KOHM"), 1e3);
    CHECK_NEAR(set("RES", "10OHM"), 10.0);
    CHECK_NEAR(set("RES", "1MAOHM"), 1e6);
    CHECK_NEAR(set("AMPS", "10MA"), 0.01);         /* MA on amps: milliamp */
    CHECK_NEAR(set("AMPS", "1A"), 1.0);
    CHECK_NEAR(set("AMPS", "3 uA"), 3e-6);
    CHECK_NEAR(set("AMPS", "2PA"), 2e-12);
    CHECK_NEAR(set("AMPS", "1AA"), 1e-18);         /* atto-amp */
    CHECK_NEAR(set("AMPS", "1MAA"), 1e6);          /* mega-amp */
    CHECK_NEAR(set("CAP", "10PF"), 1e-11);
    CHECK_NEAR(set("CAP", "1FF"), 1e-15);          /* femto-farad */
    CHECK_NEAR(set("CAP", "1F"), 1.0);
    CHECK_NEAR(set("CAP", "2UF"), 2e-6);
    CHECK_NEAR(set("WATT", "3MW"), 3e-3);
    CHECK_NEAR(set("WATT", "2KW"), 2e3);
    CHECK_NEAR(set("IND", "4UH"), 4e-6);
    CHECK_NEAR(set("GAIN", "-3DB"), -3.0);
    CHECK_INT(viper_scpi_error_count(&g_ctx), 0);
}

static void test_time_and_celsius(void)
{
    fx_setup();
    CHECK_NEAR(set("TIM", "5MS"), 0.005);
    CHECK_NEAR(set("TIM", "2MIN"), 120.0);
    CHECK_NEAR(set("TIM", "1HOUR"), 3600.0);
    CHECK_NEAR(set("TIM", "1.5SEC"), 1.5);
    CHECK_NEAR(set("TIM", "10S"), 10.0);
    CHECK_NEAR(set("TIM", "1USEC"), 1e-6);
    CHECK_NEAR(set("TIM", "3NS"), 3e-9);
    CHECK_NEAR(set("CTMP", "20CEL"), 20.0);
    CHECK_INT(viper_scpi_error_count(&g_ctx), 0);

    (void)set("TIM", "2MMIN");                     /* MIN takes no prefix */
    CHECK_INT(err(), -131);
    (void)set("TIM", "2KHOUR");
    CHECK_INT(err(), -131);
    (void)set("CTMP", "20KCEL");
    CHECK_INT(err(), -131);
}

static void test_suffix_errors(void)
{
    fx_setup();
    (void)set("FREQ", "1V");                       /* wrong unit family */
    CHECK_INT(err(), -131);
    (void)set("FREQ", "1KHZZ");
    CHECK_INT(err(), -131);
    (void)set("FREQ", "1XHZ");
    CHECK_INT(err(), -131);
    (void)set("FREQ", "1K");                       /* prefix without unit */
    CHECK_INT(err(), -131);
    (void)set("FREQ", "1E");
    CHECK_INT(err(), -131);
    (void)set("FREQ", "1.2.3HZ");
    CHECK_INT(err(), -131);
    (void)set("FREQ", "1 2");
    CHECK_INT(err(), -131);
    (void)set("FREQ", "1KHZ2");
    CHECK_INT(err(), -131);
    CHECK_NEAR(set("FREQ", "7"), 7.0);
    CHECK_INT(viper_scpi_error_count(&g_ctx), 0);
    CHECK_NEAR(g_num, 7.0);
}

static void test_number_errors(void)
{
    fx_setup();
    (void)set("FREQ", "KHZ");                      /* no number at all */
    CHECK_INT(err(), -104);
    (void)set("FREQ", "abc");
    CHECK_INT(err(), -104);
    (void)set("FREQ", "-");
    CHECK_INT(err(), -104);
    (void)set("FREQ", ".");
    CHECK_INT(err(), -104);
    (void)set("FREQ", "1e999HZ");
    CHECK_INT(err(), -222);
    (void)set("FREQ", "1E300EXHZ");                /* overflows after scaling */
    CHECK_INT(err(), -222);
    CHECK(set("FREQ", "000000000000000000000000000000000000000000000000001.5KHZ") == 1500.0);
    CHECK_INT(err(), 0);
    fx_send("FREQ");
    CHECK_INT(err(), -109);
    CHECK_INT(viper_scpi_error_count(&g_ctx), 0);
}

static void test_plain_double_rejects_units(void)
{
    fx_setup();
    fx_send("SOUR:VOLT 1.5V");     /* callback uses the plain parser */
    CHECK_INT(err(), -104);
}

static void test_unit_with_keywords(void)
{
    fx_setup();
    fx_send("VLIM 500MV");
    CHECK_NEAR(g_vlim, 0.5);
    fx_send("VLIM MAX");
    CHECK_NEAR(g_vlim, 10.0);
    fx_send("VLIM min");
    CHECK_NEAR(g_vlim, -10.0);
    fx_send("VLIM DEF");
    CHECK_NEAR(g_vlim, 1.0);
    fx_send("VLIM -10V");
    CHECK_NEAR(g_vlim, -10.0);
    fx_send("VLIM 5");
    CHECK_NEAR(g_vlim, 5.0);
    CHECK_INT(viper_scpi_error_count(&g_ctx), 0);

    fx_send("VLIM 11V");
    CHECK_INT(err(), -222);
    fx_send("VLIM 20000MV");                        /* range checked after scaling */
    CHECK_INT(err(), -222);
    fx_send("VLIM 1KHZ");
    CHECK_INT(err(), -131);
    fx_send("VLIM");
    CHECK_INT(err(), -109);
    CHECK_NEAR(g_vlim, 5.0);
}

/* A unit table's own split() may return any multiplier. */
static int s_split_exp3;

static viper_scpi_result_t extreme_split(const viper_scpi_unit_t *list, const char *s, size_t n,
                                         size_t *num, const viper_scpi_unit_t **unit, int *exp3)
{
    (void)list;
    (void)s;
    *num = n;
    *unit = NULL;
    *exp3 = s_split_exp3;
    return VIPER_SCPI_RES_OK;
}

static void test_extreme_multiplier(void)
{
    static const viper_scpi_unit_t none[] = { { NULL, 0.0, 0 } };
    const viper_scpi_unit_table_t table = { extreme_split, none };
    double d = -1.0;

    fx_setup();
    fx_send("PARAMS 1.5");
    s_split_exp3 = 2147483647;
    CHECK_INT(num(&g_ctx, 0, &table, -HUGE_VAL, HUGE_VAL, 0.0, 0, &d, NULL),
              VIPER_SCPI_RES_ERR_OUT_OF_RANGE);
    s_split_exp3 = -2147483647 - 1;
    CHECK_INT(num(&g_ctx, 0, &table, -HUGE_VAL, HUGE_VAL, 0.0, 0, &d, NULL), 0);
    CHECK(d == 0.0);
    s_split_exp3 = 1;
    CHECK_INT(num(&g_ctx, 0, &table, -HUGE_VAL, HUGE_VAL, 0.0, 0, &d, NULL), 0);
    CHECK_NEAR(d, 1500.0);
}

static void test_api_arguments(void)
{
    double d = 0;

    fx_setup();
    fx_send("PARAMS 1KHZ");
    CHECK_INT(viper_scpi_param_number(&g_ctx, 0, NULL, &d, NULL), VIPER_SCPI_RES_ERR_PARAM_INVALID);
    CHECK_INT(num(&g_ctx, 0, &viper_scpi_units_hertz, -HUGE_VAL, HUGE_VAL, 0.0, 0, NULL, NULL),
              VIPER_SCPI_RES_ERR_PARAM_INVALID);
    CHECK_INT(num(&g_ctx, 5, &viper_scpi_units_hertz, -HUGE_VAL, HUGE_VAL, 0.0, 0, &d, NULL),
              VIPER_SCPI_RES_ERR_MISSING_PARAM);
    CHECK_INT(num(&g_ctx, 0, &viper_scpi_units_hertz, -HUGE_VAL, HUGE_VAL, 0.0, 0, &d, NULL), 0);
    CHECK_NEAR(d, 1000.0);
    CHECK_INT(num(&g_ctx, 0, &viper_scpi_units_hertz, 5.0, 1.0, 2.0, 0, &d, NULL),
              VIPER_SCPI_RES_ERR_PARAM_INVALID);
    CHECK_INT(num(&g_ctx, 0, &viper_scpi_units_hertz, 0.0, 1.0, 0.5, 0, NULL, NULL),
              VIPER_SCPI_RES_ERR_PARAM_INVALID);
    CHECK_INT(num(&g_ctx, 0, &viper_scpi_units_hertz, 0.0, 1e6, 0.5, 0, &d, NULL), 0);
    CHECK_NEAR(d, 1000.0);
    CHECK_INT(num(&g_ctx, 0, &viper_scpi_units_hertz, 0.0, 10.0, 0.5, 0, &d, NULL),
              VIPER_SCPI_RES_ERR_OUT_OF_RANGE);
}

/* A multiplier prefix scales by an exact power of ten: the value is the same
 * double as the number written with the exponent, also at a range limit. */
static void test_prefix_is_exact(void)
{
    static const char *const vals[] = { "0.07", "2.1", "2.01", "0.3", "99.9", "1.1" };
    char a[32], b[32];

    fx_setup();
    for (size_t i = 0; i < sizeof vals / sizeof vals[0]; i++) {
        double with_prefix, with_exponent;
        (void)snprintf(a, sizeof a, "%sMF", vals[i]);
        (void)snprintf(b, sizeof b, "%sE-3F", vals[i]);
        with_prefix = set("CAP", a);
        with_exponent = set("CAP", b);
        CHECK(with_prefix == with_exponent);
        (void)snprintf(a, sizeof a, "%sKHZ", vals[i]);
        (void)snprintf(b, sizeof b, "%sE3HZ", vals[i]);
        with_prefix = set("FREQ", a);
        with_exponent = set("FREQ", b);
        CHECK(with_prefix == with_exponent);
    }
    CHECK(set("CAP", "0.07MF") == 7e-5);
    CHECK(set("CAP", "1.5 E-3 MF") == 1.5e-6);   /* white space around E */
    CHECK_INT(viper_scpi_error_count(&g_ctx), 0);
}

/* #H/#Q/#B and 0x numbers give the count directly, with a unit table too. */
static void test_integer_non_decimal_with_units(void)
{
    static const viper_scpi_integer_t mv = {
        .min = -100000, .max = 100000, .units = &viper_scpi_units_volt, .exp10 = -3
    };
    int32_t v = 0;

    fx_setup();
    fx_send("PARAMS #H10,0x10,-0x10,#B101,#Q17,1.5 V");
    CHECK_INT(viper_scpi_param_integer(&g_ctx, 0, &mv, &v, NULL), 0);
    CHECK_INT(v, 16);
    CHECK_INT(viper_scpi_param_integer(&g_ctx, 1, &mv, &v, NULL), 0);
    CHECK_INT(v, 16);
    CHECK_INT(viper_scpi_param_integer(&g_ctx, 2, &mv, &v, NULL), 0);
    CHECK_INT(v, -16);
    CHECK_INT(viper_scpi_param_integer(&g_ctx, 3, &mv, &v, NULL), 0);
    CHECK_INT(v, 5);
    CHECK_INT(viper_scpi_param_integer(&g_ctx, 4, &mv, &v, NULL), 0);
    CHECK_INT(v, 15);
    CHECK_INT(viper_scpi_param_integer(&g_ctx, 5, &mv, &v, NULL), 0);
    CHECK_INT(v, 1500);
}

/* A unit table without its parser or its list is a programming error. */
static void test_incomplete_unit_table(void)
{
    static const viper_scpi_unit_t list[] = { { "PA", 1.0, 0 }, { NULL, 0, 0 } };
    static const viper_scpi_unit_table_t no_split = { NULL, list };
    static const viper_scpi_unit_table_t no_list = VIPER_SCPI_UNIT_TABLE(NULL);
    const viper_scpi_number_t a = { .max = 10.0, .units = &no_split };
    const viper_scpi_integer_t b = { .max = 10, .units = &no_list };
    double d;
    int32_t i;

    fx_setup();
    fx_send("PARAMS 5 PA");
    CHECK_INT(viper_scpi_param_number(&g_ctx, 0, &a, &d, NULL), VIPER_SCPI_RES_ERR_PARAM_INVALID);
    CHECK_INT(viper_scpi_param_integer(&g_ctx, 0, &b, &i, NULL), VIPER_SCPI_RES_ERR_PARAM_INVALID);
}

/* Unit names may hold digits, '/', '.' and '-' (IEEE 488.2 7.7.3). */
static void test_compound_unit_names(void)
{
    static const viper_scpi_unit_t list[] = {
        { "V/S", 1.0, 0 }, { "M2", 1.0, 0 }, { NULL, 0, 0 }
    };
    static const viper_scpi_unit_table_t table = VIPER_SCPI_UNIT_TABLE(list);
    double d = 0;

    fx_setup();
    fx_send("PARAMS 5 V/S,5 KV/S,3 M2,2 V/M");
    CHECK_INT(num(&g_ctx, 0, &table, -HUGE_VAL, HUGE_VAL, 0.0, 0, &d, NULL), 0);
    CHECK(d == 5.0);
    CHECK_INT(num(&g_ctx, 1, &table, -HUGE_VAL, HUGE_VAL, 0.0, 0, &d, NULL), 0);
    CHECK(d == 5000.0);
    CHECK_INT(num(&g_ctx, 2, &table, -HUGE_VAL, HUGE_VAL, 0.0, 0, &d, NULL), 0);
    CHECK(d == 3.0);
    CHECK_INT(num(&g_ctx, 3, &table, -HUGE_VAL, HUGE_VAL, 0.0, 0, &d, NULL),
              VIPER_SCPI_RES_ERR_INVALID_SUFFIX);
}

/* A user-defined unit table with scale factors and flags. */
static void test_custom_unit_table(void)
{
    static const viper_scpi_unit_t pressure_list[] = {
        { "PA", 1.0, 0 },
        { "BAR", 1e5, VIPER_SCPI_UNIT_NO_PREFIX },
        { "PSI", 6894.757, VIPER_SCPI_UNIT_NO_PREFIX },
        { NULL, 0, 0 }
    };
    static const viper_scpi_unit_table_t table = VIPER_SCPI_UNIT_TABLE(pressure_list);
    const viper_scpi_unit_table_t *pressure = &table;
    double d = 0;

    fx_setup();
    fx_send("PARAMS 2BAR,1KPA,3 psi,4MPA");
    CHECK_INT(num(&g_ctx, 0, pressure, -HUGE_VAL, HUGE_VAL, 0.0, 0, &d, NULL), 0);
    CHECK_NEAR(d, 2e5);
    CHECK_INT(num(&g_ctx, 1, pressure, -HUGE_VAL, HUGE_VAL, 0.0, 0, &d, NULL), 0);
    CHECK_NEAR(d, 1000.0);
    CHECK_INT(num(&g_ctx, 2, pressure, -HUGE_VAL, HUGE_VAL, 0.0, 0, &d, NULL), 0);
    CHECK_NEAR(d, 3 * 6894.757);
    CHECK_INT(num(&g_ctx, 3, pressure, -HUGE_VAL, HUGE_VAL, 0.0, 0, &d, NULL), 0);
    CHECK_NEAR(d, 4e-3);                            /* M = milli by default */
}

/* A prefix scales by an exact power of ten: the result is the same double
 * as the number written with the exponent, so a limit given in base units
 * is not missed by one rounding step. */
static void test_prefix_scaling_is_exact(void)
{
    fx_setup();
    CHECK(set("TIM", "10US") == 10e-6);
    CHECK(set("TIM", "100NS") == 100e-9);
    CHECK(set("TIM", "5US") == 5e-6);
    CHECK(set("TIM", "250NS") == 250e-9);
    CHECK(set("AMPS", "9MA") == 9e-3);
    CHECK(set("AMPS", "0.3MA") == 0.3e-3);
    CHECK(set("FREQ", "2.5KHZ") == 2.5e3);
    CHECK(set("FREQ", "3MHZ") == 3e6);
    CHECK(set("TIM", "1.5MIN") == 90.0);
    CHECK_INT(viper_scpi_error_count(&g_ctx), 0);
}

static int32_t s_mv;
static double s_num;
static viper_scpi_numeric_kw_t s_kw;

/* The documented spelling of both specs: designated initialisers. */
static const viper_scpi_integer_t mv_spec = {
    .min = -30000, .max = 30000, .def = 1000, .units = &viper_scpi_units_volt, .exp10 = -3
};
static const viper_scpi_number_t step_spec = {
    .min = 0.0, .max = 10.0, .def = 5.0, .units = &viper_scpi_units_hertz,
    .flags = VIPER_SCPI_NUM_UPDOWN
};

static viper_scpi_result_t cb_mv(viper_scpi_context_t *ctx)
{
    return viper_scpi_param_integer(ctx, 0, &mv_spec, &s_mv, NULL);
}

static viper_scpi_result_t cb_step(viper_scpi_context_t *ctx)
{
    return viper_scpi_param_number(ctx, 0, &step_spec, &s_num, &s_kw);
}

static int send_spec(viper_scpi_context_t *c, const char *line)
{
    viper_scpi_input_buffer(c, line, strlen(line));
    viper_scpi_input_char(c, '\n');
    return viper_scpi_error_pop(c);
}

/* The spec-driven parsers: integers in a scaled unit without floating
 * point, and doubles with units, keywords and UP/DOWN from one const. */
static void test_spec_parsers(void)
{
    static const viper_scpi_node_t root[] = {
        { "MV", cb_mv, NULL }, { "STEP", cb_step, NULL }, VIPER_SCPI_NODE_END
    };
    static const viper_scpi_config_t cfg = { .root = root };
    viper_scpi_context_t c;

    (void)viper_scpi_init(&c, &cfg);
    CHECK_INT(send_spec(&c, "MV 1.5"), 0);
    CHECK_INT(s_mv, 1500);
    CHECK_INT(send_spec(&c, "MV 1500 MV"), 0);
    CHECK_INT(s_mv, 1500);
    CHECK_INT(send_spec(&c, "MV 2.5E3mV"), 0);
    CHECK_INT(s_mv, 2500);
    CHECK_INT(send_spec(&c, "MV -0.0125V"), 0);
    CHECK_INT(s_mv, -13);                          /* -12.5 mV, half away from zero */
    CHECK_INT(send_spec(&c, "MV 1UV"), 0);
    CHECK_INT(s_mv, 0);
    CHECK_INT(send_spec(&c, "MV 30.0005"), -222);
    CHECK_INT(send_spec(&c, "MV DEF"), 0);
    CHECK_INT(s_mv, 1000);
    CHECK_INT(send_spec(&c, "MV MAX"), 0);
    CHECK_INT(s_mv, 30000);
    CHECK_INT(send_spec(&c, "MV 1HZ"), -131);
    CHECK_INT(send_spec(&c, "MV NAN"), -224);
    CHECK_INT(send_spec(&c, "MV UP"), -104);       /* no VIPER_SCPI_NUM_UPDOWN */

    CHECK_INT(send_spec(&c, "STEP 2.5KHZ"), -222);
    CHECK_INT(send_spec(&c, "STEP 2500MHZ"), -222); /* MHZ is mega */
    CHECK_INT(send_spec(&c, "STEP 2500 mHz"), -222);
    CHECK_INT(send_spec(&c, "STEP 7"), 0);
    CHECK(s_num == 7.0);
    CHECK_INT(s_kw, VIPER_SCPI_KW_NONE);
    s_num = -1.0;
    CHECK_INT(send_spec(&c, "STEP UP"), 0);
    CHECK_INT(s_kw, VIPER_SCPI_KW_UP);
    CHECK(s_num == -1.0);                          /* left to the instrument */
    CHECK_INT(send_spec(&c, "STEP MIN"), 0);
    CHECK(s_num == 0.0);
    CHECK_INT(s_kw, VIPER_SCPI_KW_MIN);

    /* UP/DOWN accepted but nowhere to report them: a programming error. */
    CHECK_INT(viper_scpi_param_number(&c, 0, &step_spec, &s_num, NULL),
              VIPER_SCPI_RES_ERR_PARAM_INVALID);
}

int main(void)
{
    test_hertz();
    test_bare_numbers_allowed();
    test_ohm_amp_farad();
    test_time_and_celsius();
    test_suffix_errors();
    test_number_errors();
    test_plain_double_rejects_units();
    test_unit_with_keywords();
    test_api_arguments();
    test_extreme_multiplier();
    test_custom_unit_table();
    test_prefix_is_exact();
    test_compound_unit_names();
    test_integer_non_decimal_with_units();
    test_incomplete_unit_table();
    test_prefix_scaling_is_exact();
    test_spec_parsers();
    return test_summary("test_units");
}
