#include <Arduino.h>
#include <esp_log.h>

#include "app/Application.h"

Application app;

// Enrollment keeps large buffers on the stack and runs TLS from loop().
SET_LOOP_TASK_STACK_SIZE(24 * 1024);

void setup() {
    Serial.begin(115200);
    app.begin();
}

void loop() {
    app.update();
}
