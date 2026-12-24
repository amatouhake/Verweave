#include <iostream>
#include <string_view>

static int failures = 0;

void check(bool condition, std::string_view what) {
    if (!condition) {
        ++failures;
        std::cerr << "failed: " << what << '\n';
    }
}

void testPacketFrame();
void testConfig();
void testTranslator();
void testBridgeDecision();
void testServerProtocol();
void testHostProtocols();
void testMessages();
void testVersionBridge();

int main() {
    testPacketFrame();
    testConfig();
    testTranslator();
    testBridgeDecision();
    testServerProtocol();
    testHostProtocols();
    testMessages();
    testVersionBridge();
    if (failures == 0) {
        std::cout << "all tests passed\n";
        return 0;
    }
    std::cerr << failures << " test(s) failed\n";
    return 1;
}
