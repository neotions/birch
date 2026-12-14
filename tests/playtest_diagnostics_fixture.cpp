// Only the test executable contains fault injection.
#include "../app/playtest_diagnostics.hpp"
#include <windows.h>

int main(int argc, char **argv) {
    namespace diag = birch::app::diagnostics;
    if (auto status = diag::launch(argc, argv, {"test", "1", "fixture"}))
        return *status;
    if (argc != 2) return 2;
    diag::location("solo", "cave", "station");
    for (int i = 0; i < 20; ++i) diag::event("tick");
    diag::event("interact");
    const std::string_view mode(argv[1]);
    if (mode == "native")
        RaiseException(0xe0110022U, EXCEPTION_NONCONTINUABLE, 0, nullptr);
    if (mode == "handled") {
        diag::exception(std::runtime_error("BIRCH_GPU: ignore-this-private-detail"));
        return 1;
    }
    return mode == "normal" ? 0 : 2;
}
