#ifndef _PROGRESS_BAR_H
#define _PROGRESS_BAR_H

#include <stdint.h>
#define PROGMODE_HORI 1
#define PROGMODE_VERT 0
#define WIDTH 128
#define HEIGHT 64

typedef struct{
	uint8_t mode;
	int16_t target_set;
	int16_t current_set;
	int16_t kp;
}PROGRESS_BAR;

void ProgressBar_Init(PROGRESS_BAR* Bar, int16_t Kp, uint8_t mode);
void ProgressBar_SetTarget(PROGRESS_BAR* Bar, uint16_t target, uint8_t total_index);
uint8_t ProgressBar_Run(PROGRESS_BAR* Bar);

#endif // _PROGRESS_BAR_H
