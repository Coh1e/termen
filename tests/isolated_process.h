#pragma once
#include "windows_process.h"
#include <gtest/gtest.h>

// CTest must see a failed run if a filter matched nothing or a test skipped.
inline int run_checked_tests() {
    int result=RUN_ALL_TESTS();
    auto tests=testing::UnitTest::GetInstance();
    if (!tests->test_to_run_count() || tests->skipped_test_count()) return 1;
    return result;
}

struct IsolatedProcess : testing::Test {
    fs::path root=fs::temp_directory_path()/("termen-test-"+to_string(GetCurrentProcessId()));
    fs::path previous=fs::current_path();
    void SetUp() override {
        ASSERT_TRUE(fs::create_directory(root));
        fs::current_path(root);
        for (auto key:{L"XDG_CONFIG_HOME",L"APPDATA"}) require(SetEnvironmentVariableW(key,root.c_str()));
    }
    void TearDown() override {
        if (fs::current_path()!=root) return;
        fs::current_path(previous);
        std::error_code ec;
        for (int n=0;n<41;++n) {
            fs::remove_all(root,ec);
            if (!ec) return;
            Sleep(50);
        }
        FAIL()<<ec.message();
    }
};
