#include "tests/includes/test_framework.h"
#include "tests/includes/test_utf8_path.h"
#include "config/ime_config.h"
#include "global/globals.h"
#include "engine/contracts/zhuyin_key_policy.h"
#include "ipc/input_key_policy.h"
#include "session/engine_input_session.h"
#include "session/session_factory.h"

#include <Windows.h>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace
{
class ScopedEnvVar
{
  public:
    ScopedEnvVar(const wchar_t *name, const std::wstring &value) : name_(name)
    {
        wchar_t *prev = nullptr;
        size_t sz = 0;
        if (_wdupenv_s(&prev, &sz, name) == 0 && prev != nullptr)
        {
            had_prev_ = true;
            prev_ = prev;
            free(prev);
        }
        _wputenv_s(name, value.c_str());
    }
    ~ScopedEnvVar()
    {
        restore();
    }
    void restore()
    {
        if (restored_)
            return;
        restored_ = true;
        _wputenv_s(name_.c_str(), had_prev_ ? prev_.c_str() : L"");
    }

  private:
    std::wstring name_;
    std::wstring prev_;
    bool had_prev_ = false;
    bool restored_ = false;
};
} // namespace

TEST_CASE(ZhuyinConfigPersistsSchemaAndForcesServerPreeditStyle)
{
    const auto root = test::TempRoot() / (L"msime-zhuyin-config-test-" + std::to_wstring(GetCurrentProcessId()));
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root / L"metasequoiaime", ec);
    std::filesystem::copy_file(MSIME_DEFAULT_CONFIG_PATH, root / L"metasequoiaime" / L"config.default.toml",
                               std::filesystem::copy_options::overwrite_existing, ec);
    REQUIRE(!ec);

    ScopedEnvVar local_app(L"LOCALAPPDATA", root.wstring());
    ScopedEnvVar config_dir(L"METASEQUOIA_IME_CONFIG_DIR", (root / L"metasequoiaime").wstring());
    ScopedEnvVar data_dir(L"METASEQUOIA_IME_DATA_DIR", (root / L"metasequoiaime").wstring());

    InitImeConfig();
    REQUIRE(SetConfiguredTsfPreeditStyle("raw"));
    REQUIRE(SetConfiguredInputScheme("quanpin"));
    REQUIRE_EQ(GlobalSettings::getTsfPreeditStyle(), std::string(GlobalSettings::TsfPreeditStyle::Raw));

    REQUIRE(SetConfiguredInputScheme("zhuyin"));
    REQUIRE_EQ(GetConfiguredInputSchemeName(), std::string("zhuyin"));
    REQUIRE(GetConfiguredInputScheme() == SchemeType::Zhuyin);
    REQUIRE(GetConfiguredActiveInputScheme() == SchemeType::Zhuyin);
    REQUIRE_EQ(DescribeEffectiveInputSessionBackendFromConfig(), std::string("engine-zhuyin"));
    // Zhuyin forces Server-driven preedit so inline composition shows converted Traditional Chinese + bopomofo.
    REQUIRE_EQ(GlobalSettings::getTsfPreeditStyle(), std::string(GlobalSettings::TsfPreeditStyle::Pinyin));

    // Switching back to quanpin restores the user's raw preedit preference.
    REQUIRE(SetConfiguredInputScheme("quanpin"));
    REQUIRE_EQ(GlobalSettings::getTsfPreeditStyle(), std::string(GlobalSettings::TsfPreeditStyle::Raw));

    data_dir.restore();
    config_dir.restore();
    local_app.restore();
    InitImeConfig();
    std::filesystem::remove_all(root, ec);
}

TEST_CASE(ZhuyinInputKeyPolicyAndSessionSmoke)
{
    REQUIRE(
        FanyImeIpc::ShouldSendCompositionReply(false, false, false, false, false, /*is_zhuyin_composition_key=*/true));
    REQUIRE(!FanyImeIpc::ShouldSendCompositionReply(false, false, false, false, false, false));

    EngineInputSession session(SchemeType::Zhuyin);
    REQUIRE(session.current_scheme_type() == SchemeType::Zhuyin);
    session.handle_key('S', 0, L's'); // ㄋ
    session.handle_key('U', 0, L'u'); // ㄧ
    REQUIRE_EQ(session.get_pinyin_segmentation_with_cases(), std::string("ㄋㄧ"));
    session.handle_key(VK_BACK, 0, L'\b');
    REQUIRE_EQ(session.get_pinyin_segmentation_with_cases(), std::string("ㄋ"));
}
