/* harness only: the types the port's shortsig sources take from windows.h */
typedef unsigned int DWORD; typedef unsigned char BYTE; typedef long LONG; typedef int BOOL; typedef void *LPVOID;
#define TRUE 1
#define FALSE 0
#define NULL ((void *) 0)
void *memset(void *, int, unsigned int);
