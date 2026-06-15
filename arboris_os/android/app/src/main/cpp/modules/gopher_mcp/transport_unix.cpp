// gopher-mcp — Transport Unix (Translation Unit)
#include "gopher_mcp.h"

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>

namespace arboris::mcp::transport {

// Implementação do transporte via soquete UNIX para IPC local
static int g_socket_fd = -1;

bool CreateUnixSocket(const char* path) {
    g_socket_fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0);
    if (g_socket_fd < 0) return false;

    struct sockaddr_un addr = {};
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);

    unlink(path);
    if (bind(g_socket_fd, reinterpret_cast<struct sockaddr*>(&addr),
             sizeof(addr)) < 0) {
        close(g_socket_fd);
        g_socket_fd = -1;
        return false;
    }

    listen(g_socket_fd, 4);
    return true;
}

void DestroyUnixSocket() {
    if (g_socket_fd >= 0) {
        close(g_socket_fd);
        g_socket_fd = -1;
    }
}

} // namespace arboris::mcp::transport
