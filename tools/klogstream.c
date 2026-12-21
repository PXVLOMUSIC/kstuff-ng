// klogstream: stream /dev/klog to a TCP collector on the PC.
// The elfldr daemon spawns this as a standalone payload; it survives other
// payload crashes as long as the console does, so it can capture the last
// kernel messages before a panic.
#include <fcntl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <signal.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <unistd.h>

#define COLLECTOR_IP "192.168.1.129"
#define COLLECTOR_PORT 9999

static int connect_collector(void)
{
    for (;;)
    {
        int s = socket(AF_INET, SOCK_STREAM, 0);
        if (s < 0)
            return -1;
        struct sockaddr_in a;
        memset(&a, 0, sizeof(a));
        a.sin_family = AF_INET;
        a.sin_port = htons(COLLECTOR_PORT);
        a.sin_addr.s_addr = inet_addr(COLLECTOR_IP);
        if (connect(s, (struct sockaddr *)&a, sizeof(a)) == 0)
            return s;
        close(s);
        usleep(500000);
    }
}

int main(void)
{
    if (fork() != 0)
        return 0;
    setsid();
    signal(SIGHUP, SIG_IGN);
    int kfd = open("/dev/klog", O_RDONLY);
    if (kfd < 0)
    {
        write(2, "klogstream: open /dev/klog failed\n", 33);
        return 1;
    }
    write(2, "klogstream: /dev/klog open, connecting collector\n", 49);
    int sock = connect_collector();
    write(2, "klogstream: collector connected, streaming\n", 42);

    size_t mlen = 0;
    if (sysctlbyname("kern.msgbuf", 0, &mlen, 0, 0) == 0 && mlen > 0 && mlen < (1 << 20))
    {
        static char mbuf[1 << 20];
        if (sysctlbyname("kern.msgbuf", mbuf, &mlen, 0, 0) == 0)
        {
            size_t off = 0;
            while (off < mlen)
            {
                ssize_t w = send(sock, mbuf + off, mlen - off, 0);
                if (w <= 0)
                    break;
                off += (size_t)w;
            }
        }
    }

    char buf[4096];
    for (;;)
    {
        ssize_t n = read(kfd, buf, sizeof(buf));
        if (n <= 0)
        {
            usleep(100000);
            continue;
        }
        ssize_t off = 0;
        while (off < n)
        {
            if (sock < 0)
                sock = connect_collector();
            ssize_t w = send(sock, buf + off, (size_t)(n - off), 0);
            if (w <= 0)
            {
                close(sock);
                sock = -1;
                continue;
            }
            off += w;
        }
    }
}
