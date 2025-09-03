#include <iostream>
#include <fstream>

int main(int argc, char* argv[])
{
    // Test 1: Basic file writing
    std::ofstream testFile("test_startup.log");
    if (testFile.is_open())
    {
        testFile << "Test program started successfully" << std::endl;
        testFile.close();
        std::cout << "Basic file writing works" << std::endl;
    }
    else
    {
        std::cout << "Failed to create test file" << std::endl;
        return 1;
    }
    
    std::cout << "Test completed successfully" << std::endl;
    return 0;
}
