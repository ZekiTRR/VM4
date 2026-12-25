#include <array>
#include <cstdint>

class Memory {

private:
    std::array<uint8_t, 65536> memory{};

public:
    Memory() = default;

    explicit Memory(const std::array<uint8_t, 65536>& initialData) {
        initialize(initialData);
    }

    void initialize(const std::array<uint8_t, 65536>& initialData);

};