/*
* mmMain entry point for Knight Lore: Vulkan 1.3 Edition
*/

#include "KnightLoreApp.hpp"

#if defined(_WIN32)
// Windows entry point
int APIENTRY WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR pCmdLine, int nCmdShow) {
    (void)hInstance; (void)hPrevInstance; (void)pCmdLine; (void)nCmdShow;
    KnightLoreApp app;
    app.initVulkan();
    app.setupWindow();
    app.prepare();
    app.renderLoop();
    return 0;
}
#else
int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    try {
        KnightLoreApp app;
        app.initVulkan();
        app.setupWindow();
        app.prepare();
        app.renderLoop();
    } catch (const std::exception& e) {
        std::cerr << "Fatal Error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
#endif
