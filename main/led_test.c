#include "led.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

void app_main(void)
{
    configure_led();

    while (1) {
        change_led("red");    // Liga vermelho
        vTaskDelay(pdMS_TO_TICKS(2000));
    
        change_led("green");  // Liga verde
        vTaskDelay(pdMS_TO_TICKS(2000));
    
        change_led("yellow"); // Liga amarelo
        vTaskDelay(pdMS_TO_TICKS(2000));
    }

}