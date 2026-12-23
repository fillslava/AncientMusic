#include "mcp/McpServer.h"

#include <filesystem>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    std::filesystem::path dataDir = "data";
    std::filesystem::path rendersDir = "renders";

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--data-dir" && i + 1 < argc) {
            dataDir = argv[++i];
        } else if (arg == "--renders-dir" && i + 1 < argc) {
            rendersDir = argv[++i];
        }
    }

    temple::McpServer server;
    if (!server.initialize(dataDir, rendersDir)) {
        std::cerr << "[temple_mcp] Warning: Belur dataset not found in " << dataDir << "\n";
    }

    // Strict MCP stdio loop: ONLY newline-delimited JSON-RPC 2.0 to stdout
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::string response = server.handleMessage(line);
        if (!response.empty()) {
            std::cout << response << "\n" << std::flush;
        }
    }
    return 0;
}
