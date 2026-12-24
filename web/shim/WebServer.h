#pragma once
#include <Arduino.h>
#include <functional>
#include <SD.h>
enum HTTPMethod { HTTP_ANY, HTTP_GET, HTTP_POST, HTTP_PUT, HTTP_DELETE };
class WebServer {
public:
    explicit WebServer(int = 80) {}
    void on(const char*, std::function<void()>) {}
    void on(const char*, HTTPMethod, std::function<void()>) {}
    void onNotFound(std::function<void()>) {}
    void begin() {}
    void stop() {}
    void handleClient() {}
    void send(int, const char*, const String&) {}
    void send(int, const char*, const char*) {}
    void sendHeader(const String&, const String&, bool = false) {}
    void setContentLength(size_t) {}
    void streamFile(File&, const char*) {}
    bool hasArg(const String&) { return false; }
    String arg(const String&) { return ""; }
    String uri() { return ""; }
};
