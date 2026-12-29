#ifndef TK8710_REGISTER_TEST_H
#define TK8710_REGISTER_TEST_H

/* Execute with the payload stopped and the port/watchdog initialized. */
int TK8710RegisterTest_Execute(void);
extern volatile int g_tk8710RegisterTestResult;
#if defined(TK8710_REGISTER_RW_TEST)
void TK8710RegisterTest_Run(void);
#endif

#endif
