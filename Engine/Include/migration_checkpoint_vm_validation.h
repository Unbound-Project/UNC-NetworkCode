#pragma once

#include "migration_checkpoint_script.h"

namespace MigrationCheckpoint {

// Local-writer grammar only. Code validation is supplied by the caller so
// this pass never links scripts, allocates VM objects, or interns names.
template <class Reader, class CheckCode>
class ScriptSegmentValidator {
public:
    ScriptSegmentValidator(Reader &reader, CheckCode &code,
                           unsigned short (&references)[ScriptObjectCapacity])
        : reader_(reader), code_(code), references_(references) {}

    bool Validate()
    {
        unsigned time = 0;
        if (!reader_.ReadInt32(time) || !Read16(objects_) || objects_ >= ScriptObjectCapacity)
            return false;
        for (unsigned i = 0; i <= objects_; ++i) references_[i] = 0;
        for (unsigned i = 1; i <= objects_; ++i)
            if (!Object()) return false;
        if (!Value(0)) return false;
        for (unsigned i = 0; i < 17; ++i) // Five VM roots and six class pairs.
            if (!ObjectReference(0)) return false;
        return reader_.AtEnd();
    }

private:
    bool ReadByte(unsigned char &value) { return reader_.Read(&value, 1); }

    bool Read16(unsigned &value)
    {
        unsigned char bytes[2];
        if (!reader_.Read(bytes, sizeof(bytes))) return false;
        value = bytes[0] | (static_cast<unsigned>(bytes[1]) << 8);
        return true;
    }

    bool ReferenceBody()
    {
        unsigned id = 0;
        if (!Read16(id) || id > objects_) return false;
        if (!id) return true;
        if (references_[id] == 0xffffu) return false;
        ++references_[id];
        return true;
    }

    bool ObjectReference(unsigned char expectedOpcode)
    {
        unsigned char opcode = 0;
        return ReadByte(opcode) && opcode == expectedOpcode && ReferenceBody();
    }

    bool ReadString(char *text, unsigned capacity)
    {
        for (unsigned i = 0; i < capacity; ++i) {
            unsigned char byte = 0;
            if (!ReadByte(byte)) return false;
            if (text) text[i] = static_cast<char>(byte);
            if (!byte) return true;
        }
        return false;
    }

    bool CodePosition()
    {
        char file[64], function[64];
        unsigned checksum = 0, position = 0;
        if (!ReadString(file, sizeof(file)) || !ReadString(function, sizeof(function)) ||
            !reader_.ReadInt32(checksum) || !reader_.ReadInt32(position)) return false;
        if (position == 0xffffffffu) return !file[0] && !function[0] && !checksum;
        if (!file[0] || !function[0] || position > 0x7fffffffu) return false;
        for (const char *p = file; *p; ++p)
            if (static_cast<unsigned char>(*p) < 0x20 || static_cast<unsigned char>(*p) > 0x7e)
                return false;
        for (const char *p = function; *p; ++p)
            if (static_cast<unsigned char>(*p) < 0x20 || static_cast<unsigned char>(*p) > 0x7e)
                return false;
        return code_(file, function, checksum, position);
    }

    bool Value(unsigned depth)
    {
        unsigned char opcode = 0;
        unsigned value = 0;
        if (!ReadByte(opcode)) return false;
        if (opcode == 1) return ReferenceBody();
        if (opcode & 7) return false;
        switch (opcode >> 3) {
        case 0: case 5: case 9: // Undefined, end-reference, pre-code position.
            return true;
        case 2: case 3:
            return ReadString(nullptr, 1024);
        case 4: {
            unsigned vector[3];
            return reader_.Read(vector, sizeof(vector));
        }
        case 6: case 7: case 12:
            return reader_.ReadInt32(value);
        case 8: case 10:
            return CodePosition();
        case 11: {
            unsigned count = 0;
            if (depth >= 64 || !Read16(count) || count >= 0x7c0 ||
                !CodePosition() || !ObjectReference(0) || !reader_.ReadInt32(value)) return false;
            for (unsigned i = 0; i < count; ++i)
                if (!Value(depth + 1)) return false;
            return true;
        }
        default:
            return false;
        }
    }

    bool Key(bool array)
    {
        unsigned char opcode = 0;
        if (!ReadByte(opcode)) return false;
        if (!array) {
            unsigned char bytes[3];
            return (opcode & 3) == 3 && reader_.Read(bytes, sizeof(bytes)) && bytes[2] <= 3;
        }
        if (opcode == 4) return ReadString(nullptr, 1024);
        if (opcode == 5) return ReferenceBody();
        unsigned delta = 0;
        if (opcode != 3 || !reader_.ReadInt32(delta)) return false;
        const unsigned key = 0x800000u + delta;
        return key >= 0x10000u + ScriptObjectCapacity && key <= 0xffffffu;
    }

    bool Object()
    {
        unsigned char opcode = 0;
        unsigned extra = 0;
        if (!ReadByte(opcode)) return false;
        switch (opcode) {
        case 1: case 5:
            if (!ReferenceBody()) return false;
            break;
        case 2: {
            unsigned char present = 0;
            if (!ReferenceBody() || !ReadByte(present) ||
                present > 1 || (present && !ReadString(nullptr, 1024))) return false;
            break;
        }
        case 3:
            if (!ReferenceBody() || !reader_.ReadInt32(extra) || extra > 0xffffffu)
                return false;
            break;
        case 4:
            if (!ReferenceBody() || !ObjectReference(0)) return false;
            break;
        case 20 << 3:
            if (!Read16(extra) || !Read16(extra) || extra >= 6) return false;
            break;
        case 18 << 3: case 21 << 3: case 22 << 3:
            break;
        default:
            return false;
        }
        unsigned count = 0;
        // The native loader allocates one additional child for the game root.
        if (!Read16(count) || count >= 0xffffu - children_) return false;
        children_ += count;
        for (unsigned i = 0; i < count; ++i)
            if (!Value(0) || !Key(opcode == (21 << 3))) return false;
        return true;
    }

    Reader &reader_;
    CheckCode &code_;
    unsigned short (&references_)[ScriptObjectCapacity];
    unsigned objects_ = 0, children_ = 0;
};

template <class Reader, class CheckCode>
bool CheckScriptSegmentFraming(Reader &reader, CheckCode code,
                               unsigned short (&references)[ScriptObjectCapacity])
{
    ScriptSegmentValidator<Reader, CheckCode> validator(reader, code, references);
    return validator.Validate();
}

} // namespace MigrationCheckpoint
