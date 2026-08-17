#ifndef __ENCODE_H
#define __ENCODE_H

void Encoder_Init(void);
void Encoder_Poll(void);
int16_t Encoder_Get(void);
extern volatile int16_t Target_Speed;

#endif
