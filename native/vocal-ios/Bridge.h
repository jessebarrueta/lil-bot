#pragma once
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { double start, end; int pitch; } VPNote;
int vpCount(void);
void vpDefaults(float *values);
void vpPreset(float *values, int index);
int vpMatch(const float *values);
unsigned vpMask(const float *values);
int vpValid(const VPNote *notes,int count);
void* vpCreate(double rate, const float *values, const VPNote *notes, int count,double glideMs);
int vpDelay(void *engine);
int vpProcess(void *engine, float *left,float *right,int count);
void vpFree(void *engine);
#ifdef __cplusplus
}
#endif
