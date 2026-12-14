#include <stdio.h>

#include "FreeRTOS.h"
#include "pico/stdlib.h"
#include "runner.h"
#include "storage.h"
#include "utils.h"

#if LIB_PICO_STDIO_UART
#include "pico/stdio_uart.h"
#endif

extern "C" void vApplicationMallocFailedHook(void) {
  LOG_ERROR("Failed malloc. OOM");
}
extern "C" void vApplicationIdleHook(void) {}
extern "C" void vApplicationStackOverflowHook(TaskHandle_t pxTask,
                                              char *pcTaskName) {
  LOG_ERROR("Stack overflow for task %s", pcTaskName);
}
extern "C" void vApplicationTickHook(void) {}

int main() {
#if LIB_PICO_STDIO_UART
  stdio_uart_init();
#endif

  if (InitializeStorage() == OK &&   //
      runner::RunnerInit() == OK &&  //
      runner::RunnerStart() == OK) {
    vTaskStartScheduler();
  }

  while (true)
    ;

  return 0;
}
