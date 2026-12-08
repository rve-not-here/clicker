#pragma once

#include <cstddef>

// Writes one logical uinput event batch to a descriptor that may be
// non-blocking. Retries short writes, EINTR, and EAGAIN so a press and its
// release are never split across a failed call.
bool writeUinputEvents(int fd, const void *data, size_t size);
