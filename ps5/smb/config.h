/* PSFlyCast - libsmb2's configuration for the PS5 payload SDK
 * (FreeBSD headers; NTLM authentication, no Kerberos). */
#define HAVE_ARPA_INET_H 1
#define HAVE_FCNTL_H 1
#define HAVE_SYS_FCNTL_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_NETDB_H 1
#define HAVE_NETINET_IN_H 1
#define HAVE_NETINET_TCP_H 1
#define HAVE_POLL_H 1
#define HAVE_SOCKADDR_LEN 1
#define HAVE_SOCKADDR_STORAGE 1
#define HAVE_STRUCT_ADDRINFO 1
#define HAVE_STRUCT_IOVEC 1
#define HAVE_LINGER 1
#define HAVE_STDINT_H 1
#define HAVE_STDIO_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRINGS_H 1
#define HAVE_STRING_H 1
#define HAVE_SYS_IOCTL_H 1
#define HAVE_SYS_POLL_H 1
#define HAVE_SYS_SOCKET_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_SYS_UIO_H 1
#define HAVE_SYS__IOVEC_H 1
#define HAVE_TIME_H 1
#define HAVE_SYS_TIME_H 1
#define HAVE_UNISTD_H 1
#define HAVE_SYS_UNISTD_H 1
#define HAVE_ERRNO_H 1
#define HAVE_SYS_ERRNO_H 1
/* Its random numbers (the client's challenge, salts and encryption's nonces) are
 * the console's, as the title's TLS has them: CMakeLists.txt gives the name
 * arc4random_buf to the platform layer's ps5_arc4random_buf. */
#define HAVE_ARC4RANDOM_BUF 1
#define STDC_HEADERS 1
#define PACKAGE "libsmb2"
#define PACKAGE_NAME "libsmb2"
#define PACKAGE_VERSION "6"
#define VERSION "6"
