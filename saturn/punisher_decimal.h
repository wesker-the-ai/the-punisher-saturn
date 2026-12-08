#ifndef PUNISHER_DECIMAL_H
#define PUNISHER_DECIMAL_H
#include <stdint.h>
/* Packed BCD subtraction for valid digits 00..99. Returns the low byte,
 * updates borrow/extend; the translator owns sticky Z and C. N/V are not
 * defined by SBCD. No promise is made for invalid decimal digits. */
uint32_t punisher_sbcd(uint32_t destination,uint32_t source,int *extend);
/* Valid packed BCD addition; updates carry/extend. The caller owns sticky Z. */
uint32_t punisher_abcd(uint32_t destination,uint32_t source,int *extend);
#endif
