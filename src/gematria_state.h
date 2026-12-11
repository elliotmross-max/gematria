/* GENERATED target for Phase 1. Replace the body of struct gematria_state_t
 * in gematria.c with this. Raw knobs live in p_*; computed values in eff_*. */
struct gematria_state_t {
    float sr, sr_inv;

    /* capture ring */
    float *ring_l, *ring_r;
    unsigned wpos;
    unsigned rd[4];
    float    rd_gain[4];
    int      rd_pit[4];

    /* clock */
    float clk_phase;
    int   step, bar_step;
    unsigned seq_seed;
    int   metre;
    int   metre_num, metre_den;

    /* filter (two characters) */
    float gl_ic1_l, gl_ic2_l, gl_ic1_r, gl_ic2_r;
    float flt_ic1_l, flt_ic2_l, flt_ic1_r, flt_ic2_r;

    /* echo */
    float *echo_l, *echo_r;
    unsigned echo_len, echo_w;
    float echo_damp_l, echo_damp_r;
    unsigned echo_step, echo_idx;

    /* reverb */
    float *comb_l[6], *comb_r[6];
    unsigned comb_len[6], comb_i[6];
    float comb_lp_l[6], comb_lp_r[6];
    float *ap_l[3], *ap_r[3];
    unsigned ap_len[3], ap_i[3];

    /* modulation sources */
    gm_slot_t slot[GM_MOD_SLOTS];
    float clk_a, clk_b, sh_val, sh_slewed, env_val;
    float clk_a_ph, clk_b_ph;
    unsigned sh_seed;

    /* raw knobs, written only by set_* */
    float p_send, p_mix, p_output;
    float p_echo_fb, p_echo_tone, p_echo_level;
    float p_reverb, p_reverb_decay, p_predelay, p_width;
    float p_cutoff, p_reso, p_sweep, p_link, p_dyn_sens;
    float p_swing, p_dynamics, p_makeup;
    float p_s1_amt, p_s2_amt;
    int   p_echo_div, p_pattern, p_tape, p_decoder;
    int   p_filt_type, p_order, p_shape, p_circuit, p_s1_src, p_s1_dst, p_s2_dst;

    /* computed once per block: raw + matrix, never written back to p_* */
    float eff_echo_fb, eff_echo_tone, eff_echo_level;
    float eff_reverb, eff_reverb_decay, eff_cutoff, eff_reso;
    float eff_mix, eff_swing, eff_tone;

    /* host */
    float host_bpm;

    /* compressor */
    float c_env, c_gr, c_det;
    int   comp_on;

    float wet, dry;
    int   decoder;
};
