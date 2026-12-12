#include "preproc.h"
#include "io.h"
#include <string>
#include <cerrno>
#include <cstring>
#include <limits>

char *ReadFileToBuffer(const char *filename, bool isStdin, long *size)
{
    FILE *fp;
    if (isStdin)
        fp = stdin;
    else
        fp = std::fopen(filename, "rb");

    if (fp == NULL)
        FATAL_ERROR("Failed to open \"%s\" for reading.\n", filename);

    *size = 0;
    char *buffer = (char *)malloc(CHUNK_SIZE + 1);
    if (buffer == NULL) {
        FATAL_ERROR("Failed to allocate memory to process file \"%s\"!", filename);
    }

    std::size_t numAllocatedBytes = CHUNK_SIZE + 1;
    std::size_t bufferOffset = 0;
    std::size_t count;

    while ((count = std::fread(buffer + bufferOffset, 1, CHUNK_SIZE, fp)) != 0) {
        if (count > static_cast<std::size_t>(std::numeric_limits<long>::max() - *size)) {
            FATAL_ERROR("Input file \"%s\" is too large to preprocess.", filename);
        }
        *size += count;
        bufferOffset += count;
        if (std::feof(fp) || std::ferror(fp)) {
            break;
        }
        if (numAllocatedBytes - bufferOffset <= CHUNK_SIZE) {
            // Large generated scripts otherwise reallocate for every chunk.
            if (numAllocatedBytes > std::numeric_limits<std::size_t>::max() / 2) {
                FATAL_ERROR("Input file \"%s\" is too large to preprocess.", filename);
            }
            numAllocatedBytes *= 2;
            buffer = (char *)realloc(buffer, numAllocatedBytes);
            if (buffer == NULL) {
                FATAL_ERROR("Failed to allocate memory to process file \"%s\"!", filename);
            }
        }
    }
    if (std::ferror(fp)) {
        FATAL_ERROR("Failed to read \"%s\". (error: %s)", filename, std::strerror(errno));
    }

    buffer[*size] = 0;

    std::fclose(fp);
    return buffer;
}
