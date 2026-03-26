#ifndef WEB_CONTROL_H
#define WEB_CONTROL_H

#include "esp_http_server.h"
#include "RP2040IIC.h"
#include "aht30_sensor.h"
#include "sc7a20h.h"

class WebControl {
public:
    WebControl(Rp2040* rp2040, Aht30Sensor* aht30, Sc7a20hSensor* sc7a20h);
    ~WebControl();
    esp_err_t Start();
    void Stop();

private:
    httpd_handle_t server_ = nullptr;
    Rp2040* rp2040_;
    Aht30Sensor* aht30_;
    Sc7a20hSensor* sc7a20h_;

    static esp_err_t IndexHandler(httpd_req_t* req);
    static esp_err_t SensorsHandler(httpd_req_t* req);
    static esp_err_t ServoHandler(httpd_req_t* req);
    static esp_err_t ServoAllHandler(httpd_req_t* req);
    static esp_err_t RgbHandler(httpd_req_t* req);
};

#endif
