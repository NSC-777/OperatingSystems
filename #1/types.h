typedef unsigned int   uint;
typedef unsigned short ushort;
typedef unsigned char  uchar;
typedef uint pde_t;
//off_t를 32bit 정수로 정의 (음수처리는 따로 구현)
#ifndef _STDIO_H
typedef int off_t;
#endif

