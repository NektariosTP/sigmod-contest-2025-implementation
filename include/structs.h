#include <cstdint>

namespace Contest {

// ============================================================================
// StringIndex: 64-bit struct to index strings in columnar storage
// Saves index instead of actual string data (std::string) which is inefficient.
// ============================================================================
struct StringIndex {
    uint64_t bits;

    // Default constructor (Invalid ID)
    // Sets all bits to 0.
    StringIndex() : bits(0) {}

    // Parameterized constructor
    // Initially sets all bits to 0.
    StringIndex(uint8_t table_id, uint8_t column_id, uint32_t page_id, uint16_t offset, bool is_null = false) : bits(0) {
        // bits are masked (extracted) with &, then shifted to their positions with << and finally set with OR (|).
        // unit64_t(...) is needed to ensure valid bitwise operations.
        // ex. shifting table_id (uint8_t) by 54 bits would result in undefined behavior.

        // bit [63]    : Unused
        // bit [62]    : Null bit (1 = Null, 0 = Valid Value)
        if (is_null) {
            bits |= (uint64_t(1) << 62);
        }

        if (!is_null) {
            // bit [54-61] : Table ID (8 bits)
            // Table ID identifies which input table the string belongs to.
            bits |= (uint64_t(table_id) & 0xFF) << 54;
            // bit [46-53] : Column ID (8 bits)
            // Column ID identifies which column in the table the string belongs to.
            bits |= (uint64_t(column_id) & 0xFF) << 46;
            // bit [16-45] : Page ID (30 bits)
            // Page ID identifies which page in the column the string is stored in.
            bits |= (uint64_t(page_id) & 0x3FFFFFFF) << 16;
            // bit [0-15]  : Offset (16 bits)
            // Offset identifies the position of the string within the page.
            bits |= (uint64_t(offset) & 0xFFFF);
        }
    }

    // Getters
    // Use const to allow calling on const instances and ensure no modification.
    bool is_string_null() const { return (bits >> 62) & 1; }

    uint8_t get_table_id() const { return (bits >> 54) & 0xFF; };
    uint8_t get_column_id() const { return (bits >> 46) & 0xFF; };
    uint32_t get_page_id() const { return (bits >> 16) & 0x3FFFFFFF; };
    uint16_t get_offset() const { return bits & 0xFFFF; };
};

// ============================================================================
// value_t: Union type to hold either int32_t or StringIndex
// ============================================================================
struct value_t {
    // union used to share memory for either int_value or str_index.
    // Size of union is equal to the size of the largest member. (max 64 bits in this case)
    union {
        int32_t      int_value;
        StringIndex  str_index;
    };

    // Default constructor
    value_t() { str_index.bits = 0; }

    // Parameterized Constructors
    // Converting constructor for int32_t
    value_t(int32_t val) {
        // Cast to uint32_t to avoid sign extension issues with negative values.
        // ex. negative int32_t without static_cast<uint32_t> could destroy metadata of StringIndex upper bits. 
        // Cast to uint64_t to zero upper bits.
        // Finally, assign to bits.
        str_index.bits = static_cast<uint64_t>(static_cast<uint32_t>(val));
    }

    // Converting constructor for StringIndex
    value_t(StringIndex str_idx) : str_index(str_idx) {};

    // Accessors
    // Works for both int32_t (should be 0) and StringIndex (Null bit mentioned previously).
    bool is_null() const { return str_index.is_string_null(); }

    // Users must check is_null() before calling these methods.
    // Returns 32 or 64 bit values based on stored type.
    int32_t as_int() const { return int_value; }
    StringIndex as_string_id() const { return str_index; }

    // Operator "==" overload
    bool operator==(const value_t& other) const {
        // Compare the bits using str_index.bits to cover both types.
        return str_index.bits == other.str_index.bits;
    }
};

} // namespace Contest