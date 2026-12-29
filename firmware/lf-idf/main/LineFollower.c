#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <driver/gpio.h>
#include <esp_timer.h>
#include <esp_log.h>

#include <wifi_provisioner.h>
#include <mdns.h>

#include "http_server.h"
#include "pwm.h"

#define TAG "LineFollower"

#define LED_PIN GPIO_NUM_8

uint8_t led_state = 1;
uint32_t led_timer = 0;
uint32_t led_interval = 500 * 1000;

#define MOTOR_PWM_FREQUENCY 10000

#define LEFT_MOTOR_PIN GPIO_NUM_4
#define RIGHT_MOTOR_PIN GPIO_NUM_3

#define LEFT_MAX_SPEED 0.97
#define LEFT_MIN_SPEED 0.5 //! the wheels just whine and don't move at anything below this

#define RIGHT_MAX_SPEED 1.0
#define RIGHT_MIN_SPEED 0.5 //! the wheels just whine and don't move at anything below this

uint8_t left_channel = 0;
uint8_t right_channel = 0;

#define SENSOR_COUNT 8

// sensors
const gpio_num_t sensorPins[SENSOR_COUNT] = {
    GPIO_NUM_5, // left side of board
    GPIO_NUM_6, // left side of board
    GPIO_NUM_7, // left side of board

    GPIO_NUM_2, // right side of board 
    GPIO_NUM_1, // right side of board

    GPIO_NUM_10, // left side of board
    GPIO_NUM_20, // left side of board
    GPIO_NUM_21, // left side of board
};

uint previous_sensor_values[SENSOR_COUNT] = {0, 0, 0, 0, 0, 0, 0, 0};
uint sensor_values[SENSOR_COUNT] = {0, 0, 0, 0, 0, 0, 0, 0};

// #define LEFT_SENSE_MASK BIT2
// #define MID_SENSE_MASK BIT1
// #define RIGHT_SENSE_MASK BIT0

// int sense3 = 0b000;

typedef enum Wheel
{
    LEFT_WHEEL,
    RIGHT_WHEEL,
} Wheel;

void update_wheel(Wheel wheel, double speed)
{
    if (wheel == LEFT_WHEEL)
    {
        pwm_update_duty(left_channel, speed);
    }
    else if (wheel == RIGHT_WHEEL)
    {
        pwm_update_duty(right_channel, speed);
    }
}

void test_motors()
{
    uint16_t update_interval = 1 * 1000;
    double update_step = 0.1; // 10% increments to speed

    for (double i = LEFT_MIN_SPEED; i <= LEFT_MAX_SPEED; i += update_step)
    {
        update_wheel(LEFT_WHEEL, i);
        vTaskDelay(update_interval / portTICK_PERIOD_MS);
    }
    update_wheel(LEFT_WHEEL, 0.0);

    vTaskDelay(3000 / portTICK_PERIOD_MS);

    for (double i = RIGHT_MIN_SPEED; i <= RIGHT_MAX_SPEED; i += update_step)
    {
        update_wheel(RIGHT_WHEEL, i);
        vTaskDelay(update_interval / portTICK_PERIOD_MS);
    }
    update_wheel(RIGHT_WHEEL, 0.0);
}

void init_motors()
{
    pwm_init(MOTOR_PWM_FREQUENCY);

    // configure pins
    gpio_set_direction(LEFT_MOTOR_PIN, GPIO_MODE_OUTPUT);
    left_channel = pwm_enable(LEFT_MOTOR_PIN);

    gpio_set_direction(RIGHT_MOTOR_PIN, GPIO_MODE_OUTPUT);
    right_channel = pwm_enable(RIGHT_MOTOR_PIN);
}

void init_sensors()
{
    for (uint i = 0; i < SENSOR_COUNT; i++)
    {
        gpio_set_direction(sensorPins[i], GPIO_MODE_INPUT);
    }
}
void update_sensor_values()
{
    for (uint i = 0; i < SENSOR_COUNT; i++)
    {
        uint level = gpio_get_level(sensorPins[i]);
        previous_sensor_values[i] = sensor_values[i]; // save the current state
        sensor_values[i] = level;
    }
}
void print_sensor_values()
{
    ESP_LOGI(TAG, "%u %u %u %u %u %u %u %u\n",
             sensor_values[0],
             sensor_values[1],
             sensor_values[2],
             sensor_values[3],
             sensor_values[4],
             sensor_values[5],
             sensor_values[6],
             sensor_values[7]);
}
bool sensor_values_did_change()
{
    for (uint i = 0; i < SENSOR_COUNT; i++)
    {
        if (sensor_values[i] != previous_sensor_values[i])
        {
            return true;
        }
    }
    return false;
}

void test_sensors()
{
    while (true)
    {
        update_sensor_values();
        if (sensor_values_did_change())
        {
            print_sensor_values();
        }
        vTaskDelay(50 / portTICK_PERIOD_MS); // check every 50 milliseconds
    }
}

void start_mdns_service()
{
    // initialize mDNS service
    esp_err_t err = mdns_init();
    if (err)
    {
        printf("MDNS Init failed: %d\n", err);
        return;
    }

    // set hostname
    mdns_hostname_set("line-follower");

    // set default instance
    mdns_instance_name_set(TAG);
}

#ifdef SENSE3
void init3()
{
    gpio_set_direction(LEFT_SENSOR_PIN, GPIO_MODE_INPUT);
    gpio_set_direction(MID_SENSOR_PIN, GPIO_MODE_INPUT);
    gpio_set_direction(RIGHT_SENSOR_PIN, GPIO_MODE_INPUT);
}

void line3()
{
    // Logic for following a black line on white surface
    // where white = 1 and black = 0 per sensor
    int left_sense = !gpio_get_level(LEFT_SENSOR_PIN);
    int mid_sense = !gpio_get_level(MID_SENSOR_PIN);
    int right_sense = !gpio_get_level(RIGHT_SENSOR_PIN);

    ESP_LOGI(TAG, "L: %i, M: %i, R: %i\n", left_sense, mid_sense, right_sense);

    if (left_sense && mid_sense && right_sense) // full stop
    {
        update_wheel(LEFT_WHEEL, 0.0);
        update_wheel(RIGHT_WHEEL, 0.0);
    }

    else if (
        (!left_sense && mid_sense && right_sense) ||
        (!left_sense && !mid_sense && right_sense)) // right turn
    {
        update_wheel(LEFT_WHEEL, LEFT_MAX_SPEED);
        update_wheel(RIGHT_WHEEL, 0.0);
    }

    else if (
        (left_sense && mid_sense && !right_sense) ||
        (left_sense && !mid_sense && !right_sense)) // left turn
    {
        update_wheel(LEFT_WHEEL, 0.0);
        update_wheel(RIGHT_WHEEL, RIGHT_MAX_SPEED);
    }
    else // full throttle
    {
        update_wheel(LEFT_WHEEL, LEFT_MAX_SPEED);
        update_wheel(RIGHT_WHEEL, RIGHT_MAX_SPEED);
    }

    // TODO: Add course correction for 000
}
#endif

void app_main(void)
{
    gpio_set_direction(GPIO_MODE_OUTPUT, LED_PIN);
    gpio_set_level(LED_PIN, 0);

    init_motors();
    test_motors();
    init_sensors();
    test_sensors();
    // init3();

    while (true)
    {
        // line3(); // track a line using 3 sensors
        vTaskDelay(1);
    }
}

//
void _app_main(void)
{
    // Configure and start the provisioner
    wifi_prov_config_t config = WIFI_PROV_DEFAULT_CONFIG();
    config.ap_ssid = TAG;

    ESP_ERROR_CHECK(wifi_prov_start(&config));

    // Block until connected (or use the event callback for non-blocking)
    wifi_prov_wait_for_connection(portMAX_DELAY);

    start_mdns_service();

    // start webserver
    httpd_handle_t server = start_webserver();
    register_uris(server);

    gpio_set_direction(GPIO_MODE_OUTPUT, LED_PIN);
    gpio_set_level(LED_PIN, 0);

    init_motors();

    test_motors();

    while (true)
    {
        vTaskDelay(1);
    }
}
