/* What PostgreSQL's own configure script would find out, for the files of its client library that we build. Written by
   hand, because that script needs tools that a machine with Visual Studio lacks. It covers 64-bit Linux and Windows. */
#ifndef JUMPER_PG_CONFIG_H
#define JUMPER_PG_CONFIG_H

#define PG_MAJORVERSION "17"
#define PG_MAJORVERSION_NUM 17
#define PG_MINORVERSION_NUM 12
#define PG_VERSION "17.12"
#define PG_VERSION_NUM 170012
#define PG_VERSION_STR "PostgreSQL 17.12, client library built by Jumpercable"
#define PACKAGE_BUGREPORT "the Jumpercable project"
#define PACKAGE_NAME "PostgreSQL"
#define PACKAGE_URL "https://www.postgresql.org/"

#define DEF_PGPORT 5432
#define DEF_PGPORT_STR "5432"
#define PG_KRB_SRVNAM "postgres"
#define BLCKSZ 8192
#define XLOG_BLCKSZ 8192
#define RELSEG_SIZE 131072
#define MEMSET_LOOP_LIMIT 1024

#define ALIGNOF_SHORT 2
#define ALIGNOF_INT 4
#define ALIGNOF_DOUBLE 8
#define MAXIMUM_ALIGNOF 8
#define SIZEOF_BOOL 1
#define SIZEOF_OFF_T 8
#define SIZEOF_SIZE_T 8
#define SIZEOF_VOID_P 8

#define HAVE_INET_PTON 1
#define HAVE_INTTYPES_H 1
#define HAVE_SOCKLEN_T 1
#define HAVE_STDINT_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRING_H 1
#define HAVE__STATIC_ASSERT 1
#define PG_USE_STDBOOL 1
#define STDC_HEADERS 1
#define pg_restrict __restrict

/* Our own copies of these come from the archive, whatever the system has. */
#define HAVE_DECL_STRLCAT 0
#define HAVE_DECL_STRLCPY 0
#define HAVE_DECL_STRCHRNUL 0
#define HAVE_DECL_MEMSET_S 0
#define HAVE_DECL_TIMINGSAFE_BCMP 0
#define HAVE_DECL_FDATASYNC 0
#define HAVE_DECL_F_FULLFSYNC 0

#ifdef _MSC_VER
#define ALIGNOF_LONG 4
#define SIZEOF_LONG 4
#define HAVE_LONG_LONG_INT_64 1
#define INT64_MODIFIER "ll"
#define HAVE_DECL_STRNLEN 1
#define PG_C_PRINTF_ATTRIBUTE printf
#define PG_CXX_PRINTF_ATTRIBUTE printf
#else
#define ALIGNOF_LONG 8
#define SIZEOF_LONG 8
#define HAVE_LONG_INT_64 1
#define INT64_MODIFIER "l"
#define HAVE_DECL_STRNLEN 1
#define PG_C_PRINTF_ATTRIBUTE printf
#define PG_CXX_PRINTF_ATTRIBUTE printf
#define HAVE_EXPLICIT_BZERO 1
#define HAVE_INET_ATON 1
#define HAVE_LANGINFO_H 1
#define HAVE_POLL 1
#define HAVE_POLL_H 1
#define HAVE_STRERROR_R 1
#define HAVE_STRINGS_H 1
#define HAVE_STRSIGNAL 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_TERMIOS_H 1
#define HAVE_UNISTD_H 1
#define HAVE__BUILTIN_BSWAP16 1
#define HAVE__BUILTIN_BSWAP32 1
#define HAVE__BUILTIN_BSWAP64 1
#define HAVE__BUILTIN_CLZ 1
#define HAVE__BUILTIN_CTZ 1
#define HAVE__BUILTIN_CONSTANT_P 1
#define HAVE__BUILTIN_TYPES_COMPATIBLE_P 1
#define HAVE__BUILTIN_UNREACHABLE 1
#endif

#endif
