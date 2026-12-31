#include "FactoryPresets.h"

namespace refvox
{

const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> presets {
        { "Default", {} },

        // 디지털 명료도: 빠른 FET로 피크를 잡고 선명한 최소 위상 EQ와 Air를 더함.
        { "Modern Clean Pop", {
            { P::rep_hpf, 95 }, { P::rep_depth, 45 }, { P::rep_sens, 55 },
            { P::dyn_freq, 3200 }, { P::dyn_q, 2 }, { P::dyn_thresh, -30 }, { P::dyn_range, -4 },
            { P::vox_mix, 10 }, { P::vox_detune, 7 }, { P::vox_delay, 14 },
            { P::ca_model, 1 }, { P::ca_thresh, -18 }, { P::ca_ratio, 4 }, { P::ca_attack, 3 }, { P::ca_release, 80 }, { P::ca_makeup, 3 }, { P::ca_os, 2 },
            { P::sat_drive, 1.5f }, { P::sat_mix, 50 }, { P::air_amount, 22 }, { P::air_freq, 10000 },
            { P::cb_thresh, -20 }, { P::cb_ratio, 2 }, { P::cb_attack, 15 }, { P::cb_auto, 1 }, { P::cb_makeup, 1.5f },
            { P::ds_freq, 6000 }, { P::ds_thresh, -9 }, { P::ds_range, 8 },
            { P::eq_mode, 1 }, { P::ls_freq, 140 }, { P::ls_gain, -1.5f }, { P::b1_freq, 320 }, { P::b1_gain, -2 }, { P::b1_q, 1.2f },
            { P::b3_freq, 3500 }, { P::b3_gain, 1.5f }, { P::b3_q, 0.8f }, { P::hs_freq, 11000 }, { P::hs_gain, 2.5f },
            { P::dl_time, 180 }, { P::dl_fb, 15 }, { P::dl_mix, 4 }, { P::dl_hp, 300 }, { P::dl_lp, 6000 },
            { P::rv_type, 0 }, { P::rv_pre, 30 }, { P::rv_decay, 1.1f }, { P::rv_damp, 9000 }, { P::rv_mix, 8 } } },

        // 새추레이션과 옵티컬 컴프 중심.
        { "Warm Analog Tape", {
            { P::rep_hpf, 70 }, { P::rep_slope, 0 }, { P::rep_depth, 25 },
            { P::ca_model, 0 }, { P::ca_thresh, -26 }, { P::ca_ratio, 3.5f }, { P::ca_attack, 12 }, { P::ca_release, 220 }, { P::ca_makeup, 4 },
            { P::sat_model, 1 }, { P::sat_drive, 9 }, { P::sat_mix, 85 },
            { P::cb_thresh, -18 }, { P::cb_ratio, 1.8f }, { P::cb_attack, 30 }, { P::cb_release, 300 }, { P::cb_makeup, 1 },
            { P::ds_freq, 5000 }, { P::ds_thresh, -11 }, { P::ds_range, 5 },
            { P::eq_mode, 0 }, { P::ls_freq, 160 }, { P::ls_gain, 2 }, { P::b1_freq, 400 }, { P::b1_gain, -1.5f }, { P::b3_freq, 2500 }, { P::b3_gain, 1 },
            { P::hs_freq, 8000 }, { P::hs_gain, -1 },
            { P::dl_time, 320 }, { P::dl_fb, 25 }, { P::dl_lp, 3000 }, { P::dl_mix, 4 }, { P::dl_pp, 0 },
            { P::rv_type, 0 }, { P::rv_pre, 15 }, { P::rv_decay, 1.6f }, { P::rv_damp, 4500 }, { P::rv_mix, 9 } } },

        // 대역을 좁히고 디지털 클리핑을 더함.
        { "Radio / Telephone", {
            { P::rep_hpf, 400 }, { P::rep_slope, 1 }, { P::rep_depth, 0 },
            { P::vox_width, 0 },
            { P::ca_model, 1 }, { P::ca_thresh, -30 }, { P::ca_ratio, 10 }, { P::ca_attack, 0.5f }, { P::ca_release, 60 }, { P::ca_makeup, 8 },
            { P::sat_model, 0 }, { P::sat_drive, 14 }, { P::dig_mode, 1 }, { P::dig_amount, 35 },
            { P::cb_on, 0 }, { P::ds_on, 0 },
            { P::eq_mode, 1 }, { P::ls_freq, 500 }, { P::ls_gain, -15 }, { P::b1_freq, 250 }, { P::b1_gain, -10 }, { P::b1_q, 0.7f },
            { P::b2_freq, 1500 }, { P::b2_gain, 6 }, { P::b2_q, 0.9f }, { P::b4_freq, 9000 }, { P::b4_gain, -15 }, { P::b4_q, 0.4f },
            { P::hs_freq, 3500 }, { P::hs_gain, -15 },
            { P::rv_mix, 0 }, { P::out_gain, 3 } } },

        // 긴 테일과 부드러운 하이컷.
        { "Lush Ballad Space", {
            { P::rep_hpf, 85 }, { P::rep_depth, 30 },
            { P::vox_mix, 14 }, { P::vox_detune, 11 }, { P::vox_delay, 18 }, { P::vox_width, 120 },
            { P::ca_model, 0 }, { P::ca_thresh, -24 }, { P::ca_ratio, 3 }, { P::ca_attack, 15 }, { P::ca_release, 250 }, { P::ca_makeup, 3 },
            { P::sat_model, 0 }, { P::sat_drive, 3 }, { P::sat_mix, 60 }, { P::air_amount, 12 },
            { P::cb_thresh, -20 }, { P::cb_ratio, 1.8f }, { P::cb_auto, 1 }, { P::cb_makeup, 1 },
            { P::ds_thresh, -11 }, { P::ds_range, 7 },
            { P::eq_mode, 0 }, { P::ls_gain, 1 }, { P::b1_freq, 350 }, { P::b1_gain, -1.5f }, { P::hs_freq, 12000 }, { P::hs_gain, 1.5f },
            { P::dl_time, 420 }, { P::dl_fb, 35 }, { P::dl_hp, 300 }, { P::dl_lp, 3500 }, { P::dl_mix, 9 },
            { P::rv_type, 1 }, { P::rv_pre, 45 }, { P::rv_decay, 4.2f }, { P::rv_damp, 4000 }, { P::rv_diff, 90 }, { P::rv_shim, 12 }, { P::rv_mix, 22 } } },

        // 크러셔, 타이트한 컴프, 짧은 딜레이.
        { "Hyper / Glitch Vocal", {
            { P::rep_hpf, 140 }, { P::rep_depth, 40 },
            { P::vox_mix, 35 }, { P::vox_detune, 22 }, { P::vox_delay, 9 }, { P::vox_width, 150 },
            { P::ca_model, 1 }, { P::ca_thresh, -30 }, { P::ca_ratio, 12 }, { P::ca_attack, 0.3f }, { P::ca_release, 40 }, { P::ca_makeup, 8 },
            { P::sat_model, 0 }, { P::sat_drive, 6 }, { P::dig_mode, 2 }, { P::dig_amount, 68 }, { P::air_amount, 45 }, { P::air_freq, 8000 },
            { P::cb_thresh, -16 }, { P::cb_ratio, 4 }, { P::cb_attack, 1 }, { P::cb_release, 60 }, { P::cb_makeup, 1 },
            { P::ds_thresh, -8 }, { P::ds_range, 9 },
            { P::eq_mode, 1 }, { P::ls_gain, -4 }, { P::b1_gain, -3 }, { P::b3_gain, 2 }, { P::hs_gain, 3 },
            { P::dl_time, 75 }, { P::dl_fb, 40 }, { P::dl_hp, 500 }, { P::dl_lp, 9000 }, { P::dl_mix, 14 },
            { P::rv_type, 2 }, { P::rv_pre, 5 }, { P::rv_decay, 0.6f }, { P::rv_damp, 10000 }, { P::rv_mix, 9 }, { P::out_gain, -2 } } },
    };
    return presets;
}

bool isPresetNeutral (P p) noexcept
{
    constexpr P kept[] = { P::bypass, P::matchAmount, P::matchEq, P::matchComp, P::matchSat, P::matchSpace, P::in_trim, P::in_phase };
    return std::find (std::begin (kept), std::end (kept), p) != std::end (kept);
}

} // namespace refvox
