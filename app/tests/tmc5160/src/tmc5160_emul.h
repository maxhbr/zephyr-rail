/*
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef TMC5160_EMUL_H_
#define TMC5160_EMUL_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Without power all replies are 0, coming back sets the registers to reset */
void tmc5160_emul_power(bool on);
uint32_t tmc5160_emul_get(uint8_t reg);
void tmc5160_emul_set_gstat(uint32_t flags);
double tmc5160_emul_max_speed(void);
int32_t tmc5160_emul_max_position(void);
void tmc5160_emul_reset_stats(void);

#ifdef __cplusplus
}
#endif

#endif /* TMC5160_EMUL_H_ */
