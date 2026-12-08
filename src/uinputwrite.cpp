#include "uinputwrite.h"

#include <cerrno>

#include <poll.h>
#include <unistd.h>

bool writeUinputEvents(int fd, const void *data, size_t size) {
    const char *bytes = static_cast<const char *>(data);
    size_t written = 0;

    while (written < size) {
        const ssize_t result = ::write(fd, bytes + written, size - written);
        if (result > 0) {
            written += static_cast<size_t>(result);
            continue;
        }
        if (result < 0 && errno == EINTR)
            continue;
        if (result < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            struct pollfd descriptor {};
            descriptor.fd = fd;
            descriptor.events = POLLOUT;
            const int ready = ::poll(&descriptor, 1, 100);
            if (ready > 0 || (ready < 0 && errno == EINTR))
                continue;
        }
        return false;
    }
    return true;
}
