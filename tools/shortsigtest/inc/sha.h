/* harness only */
#define A_SHA_DIGEST_LEN 20
typedef struct { unsigned int FinishFlag; unsigned char HashVal[20]; unsigned int state[5]; unsigned int count[2]; unsigned char buffer[64]; } A_SHA_CTX;
void A_SHAInit(A_SHA_CTX *); void A_SHAUpdate(A_SHA_CTX *, unsigned char *, unsigned int); void A_SHAFinal(A_SHA_CTX *, unsigned char *);
