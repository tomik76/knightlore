#include "KnightLoreApp.hpp"

#if defined(_WIN32)
int APIENTRY WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR pCmdLine, int nCmdShow) {
    (void)hInstance; (void)hPrevInstance; (void)pCmdLine; (void)nCmdShow;
    for (int i = 0; i < __argc; ++i) {
        VulkanExampleBase::args.push_back(__argv[i]);
    }
    KnightLoreApp app;
    app.initVulkan();
    app.setupWindow(hInstance, nullptr);
    app.prepare();
    app.renderLoop();
    return 0;
}
#else
int main(int argc, char* argv[]) {
    for (int i = 0; i < argc; ++i) {
        VulkanExampleBase::args.push_back(argv[i]);
    }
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
