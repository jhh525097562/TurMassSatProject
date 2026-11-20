#ifndef TK8710_REGISTER_TEST_H
#define TK8710_REGISTER_TEST_H

#if defined(TK8710_REGISTER_RW_TEST)
/* Run once after port/watchdog init; Run then services the watchdog forever. */
int TK8710RegisterTest_Execute(void);
void TK8710RegisterTest_Run(void);
extern volatile int g_tk8710RegisterTestResult;
#endif

#endif
