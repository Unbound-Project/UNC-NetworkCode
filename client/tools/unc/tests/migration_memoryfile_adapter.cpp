/* Test bridge compiled against the engine's real 32-bit MemoryFile layout. */
void __cdecl Com_Error(errorParm_t, char *, ...) {}
void Com_Printf(int, char *, ...) {}

// References from the same engine object outside the test read path.
char buffer[1024];
void *LargeLocal__GetBuf(LargeLocal *) { __debugbreak(); return nullptr; }
LargeLocal *LargeLocal__LargeLocal(LargeLocal *, int) { __debugbreak(); return nullptr; }
void LargeLocal__LargeLocal_dtor(LargeLocal *) { __debugbreak(); }

uchar * __cdecl memcpy(uchar *output, uchar *input, ulong bytes)
{
    for (ulong i = 0; i < bytes; ++i) output[i] = input[i];
    return output;
}

template <>
uchar *memcpy<uchar *, uchar *, int>(uchar *output, uchar *input, int bytes)
{
    return memcpy(output, input, (ulong)bytes);
}

extern "C" bool ReadMigrationTestSegment(uchar *body, int bodySize, uchar *output, int outputSize)
{
    MemoryFile file = {};
    file.buffer = body;
    file.bufferSize = bodySize;
    file.bytesUsed = 4;
    file.compress_enabled = true;
    MemFile_ReadData(&file, 4, output);
    MemFile_ReadData(&file, outputSize - 4, output + 4);
    return !file.memoryOverflow && file.bytesUsed == bodySize &&
           file.cacheBufferUsed == file.cacheBufferAvail;
}

extern "C" bool MigrationTestReadCrossBlockString(unsigned char *body, int size)
{
    MemoryFile file = {};
    file.buffer = body;
    file.bufferSize = size;
    file.bytesUsed = 4;
    file.compress_enabled = true;
    static uchar prefix[0x7ff8 - 2];
    MemFile_ReadData(&file, sizeof(prefix), prefix);
    const char *name = MemFile_ReadCString(&file);
    return !file.memoryOverflow && name[0] == 'p' && name[1] == 'e' &&
           name[2] == 'e' && name[3] == 'r' && name[4] == 0 &&
           file.bytesUsed == size && file.cacheBufferAvail == file.cacheBufferUsed;
}
