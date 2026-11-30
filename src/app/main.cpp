#include "app/Application.hpp"

#include <Windows.h>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    spire::Application app;
    return app.run();
}
