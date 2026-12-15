#pragma once

#include "app_config.h"

#include <Windows.h>

#include <functional>
#include <vector>

namespace voicestick {

class ButtonGestureDialog {
public:
    ButtonGestureDialog(HINSTANCE instance, HWND parent, ButtonGestureConfig gestures,
                        TiltGestureConfig tilt);
    ~ButtonGestureDialog();

    void Show();

    std::function<void(ButtonGestureConfig, TiltGestureConfig)> on_saved;

private:
    static INT_PTR CALLBACK DialogProc(HWND hwnd, UINT message, WPARAM w_param, LPARAM l_param);
    INT_PTR HandleMessage(UINT message, WPARAM w_param, LPARAM l_param);
    LPCDLGTEMPLATE BuildDialogTemplate();
    void RebuildUi();
    void DestroyControls();
    void BuildControls();
    void LoadConfigIntoControls();
    void SaveSettings();
    bool IsLabelControl(HWND control) const;
    int Dp(int px) const;

    HINSTANCE instance_;
    HWND parent_;
    HWND hwnd_ = nullptr;
    ButtonGestureConfig gestures_;
    TiltGestureConfig tilt_;
    UINT dpi_ = 96;

    HWND primary_combos_[4]{};
    HWND secondary_combos_[4]{};
    HWND tilt_combos_[4]{};
    HWND tilt_enable_ = nullptr;
    HFONT ui_font_ = nullptr;
    std::vector<BYTE> dialog_template_;
    std::vector<HWND> all_controls_;
    std::vector<HWND> label_controls_;

    static constexpr int kClientWidth = 660;
    static constexpr int kClientHeight = 520;
    static constexpr UINT kIdPrimarySingle = 2101;
    static constexpr UINT kIdPrimaryDouble = 2102;
    static constexpr UINT kIdPrimaryTriple = 2103;
    static constexpr UINT kIdPrimaryLong = 2104;
    static constexpr UINT kIdSecondarySingle = 2105;
    static constexpr UINT kIdSecondaryDouble = 2106;
    static constexpr UINT kIdSecondaryTriple = 2107;
    static constexpr UINT kIdSecondaryLong = 2108;
    static constexpr UINT kIdTiltEnable = 2121;
    static constexpr UINT kIdTiltLeft = 2122;
    static constexpr UINT kIdTiltRight = 2123;
    static constexpr UINT kIdTiltForward = 2124;
    static constexpr UINT kIdTiltBack = 2125;
    static constexpr UINT kIdSave = 2111;
    static constexpr UINT kIdCancel = 2112;
};

class SettingsDialog {
public:
    SettingsDialog(HINSTANCE instance, HWND parent, AppConfig config);
    ~SettingsDialog();

    void Show();
    HWND hwnd() const { return hwnd_; }

    std::function<void(AppConfig)> on_config_changed;

private:
    static INT_PTR CALLBACK DialogProc(HWND hwnd, UINT message, WPARAM w_param, LPARAM l_param);
    INT_PTR HandleMessage(UINT message, WPARAM w_param, LPARAM l_param);
    LPCDLGTEMPLATE BuildDialogTemplate();
    void RebuildUi();
    void DestroyControls();
    void BuildControls();
    void LoadConfigIntoControls();
    void SaveSettings();
    void ShowButtonGestures();
    void ScanLocalAgents();
    void UpdateProviderVisibility();
    void ApplyTrialApiKey();
    void ChooseDebugDirectory();
    bool IsLabelControl(HWND control) const;
    int Dp(int px) const;

    HINSTANCE instance_;
    HWND parent_;
    HWND hwnd_ = nullptr;
    AppConfig config_;
    UINT dpi_ = 96;

    HWND provider_combo_ = nullptr;
    HWND api_key_edit_ = nullptr;
    HWND apply_trial_button_ = nullptr;
    HWND hotwords_edit_ = nullptr;
    HWND overlay_size_combo_ = nullptr;
    HWND mouse_sensitivity_x_combo_ = nullptr;
    HWND mouse_sensitivity_y_combo_ = nullptr;
    HWND audio_volume_combo_ = nullptr;
    HWND agent_alerts_check_ = nullptr;
    HWND agent_alerts_port_edit_ = nullptr;
    HWND agent_scan_button_ = nullptr;
    HWND llm_base_edit_ = nullptr;
    HWND llm_model_edit_ = nullptr;
    HWND llm_key_edit_ = nullptr;
    HWND refine_lang_combo_ = nullptr;
    HWND polish_level_combo_ = nullptr;
    HWND polish_mode_combo_ = nullptr;
    HWND ui_font_combo_ = nullptr;
    HWND ui_font_size_combo_ = nullptr;
    HWND debug_audio_check_ = nullptr;
    HWND debug_dir_edit_ = nullptr;
    HFONT ui_font_ = nullptr;
    std::vector<BYTE> dialog_template_;
    std::vector<HWND> all_controls_;
    std::vector<HWND> label_controls_;

    static constexpr int kClientWidth = 640;
    static constexpr int kClientHeight = 1000;
    static constexpr UINT kIdProviderCombo = 2001;
    static constexpr UINT kIdApiKeyEdit = 2002;
    static constexpr UINT kIdHotwordsEdit = 2004;
    static constexpr UINT kIdDebugAudio = 2008;
    static constexpr UINT kIdDebugDirEdit = 2009;
    static constexpr UINT kIdChooseDir = 2010;
    static constexpr UINT kIdSave = 2011;
    static constexpr UINT kIdCancel = 2012;
    static constexpr UINT kIdApplyTrialApiKey = 2013;
    static constexpr UINT kIdOpenConfigFolder = 2014;
    static constexpr UINT kIdOverlaySizeCombo = 2015;
    static constexpr UINT kIdMouseSensitivityXCombo = 2017;
    static constexpr UINT kIdMouseSensitivityYCombo = 2018;
    static constexpr UINT kIdButtonGestures = 2016;
    static constexpr UINT kIdSuggestHotwords = 2020;
    static constexpr UINT kIdLlmBaseUrl = 2021;
    static constexpr UINT kIdLlmModel = 2022;
    static constexpr UINT kIdLlmApiKey = 2023;
    static constexpr UINT kIdRefineLangCombo = 2026;
    static constexpr UINT kIdViewDeviceLog = 2027;
    static constexpr UINT kIdUiFontCombo = 2024;
    static constexpr UINT kIdUiFontSizeCombo = 2025;
    static constexpr UINT kIdAudioVolumeCombo = 2028;
    static constexpr UINT kIdAgentAlertsCheck = 2029;
    static constexpr UINT kIdAgentAlertsPort = 2030;
    static constexpr UINT kIdAgentScan = 2031;
    static constexpr UINT kIdPolishLevelCombo = 2032;
    static constexpr UINT kIdPolishModeCombo = 2033;
};

} // namespace voicestick
