#include "web_control.h"
#include <esp_log.h>
#include <cJSON.h>
#include <cstring>

#define TAG "WebControl"

extern const char web_control_html_start[] asm("_binary_web_control_html_start");
extern const char web_control_html_end[]   asm("_binary_web_control_html_end");

WebControl::WebControl(Rp2040* rp2040, Aht30Sensor* aht30, Sc7a20hSensor* sc7a20h)
    : rp2040_(rp2040), aht30_(aht30), sc7a20h_(sc7a20h) {
}

WebControl::~WebControl() {
    Stop();
}

esp_err_t WebControl::Start() {
    if (server_) return ESP_OK;

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.max_uri_handlers = 8;
    config.stack_size = 8192;

    esp_err_t ret = httpd_start(&server_, &config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start web server: %s", esp_err_to_name(ret));
        return ret;
    }

    httpd_uri_t index_uri = {
        .uri = "/", .method = HTTP_GET, .handler = IndexHandler, .user_ctx = this
    };
    httpd_uri_t sensors_uri = {
        .uri = "/api/sensors", .method = HTTP_GET, .handler = SensorsHandler, .user_ctx = this
    };
    httpd_uri_t servo_uri = {
        .uri = "/api/servo", .method = HTTP_POST, .handler = ServoHandler, .user_ctx = this
    };
    httpd_uri_t servo_all_uri = {
        .uri = "/api/servo/all", .method = HTTP_POST, .handler = ServoAllHandler, .user_ctx = this
    };
    httpd_uri_t rgb_uri = {
        .uri = "/api/rgb", .method = HTTP_POST, .handler = RgbHandler, .user_ctx = this
    };

    httpd_register_uri_handler(server_, &index_uri);
    httpd_register_uri_handler(server_, &sensors_uri);
    httpd_register_uri_handler(server_, &servo_all_uri);  // Register before /api/servo
    httpd_register_uri_handler(server_, &servo_uri);
    httpd_register_uri_handler(server_, &rgb_uri);

    ESP_LOGI(TAG, "Web control server started on port 80");
    return ESP_OK;
}

void WebControl::Stop() {
    if (server_) {
        httpd_stop(server_);
        server_ = nullptr;
    }
}

esp_err_t WebControl::IndexHandler(httpd_req_t* req) {
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, web_control_html_start,
                    web_control_html_end - web_control_html_start);
    return ESP_OK;
}

esp_err_t WebControl::SensorsHandler(httpd_req_t* req) {
    auto* self = static_cast<WebControl*>(req->user_ctx);

    float temp = 0, hum = 0;
    if (self->aht30_) {
        self->aht30_->ReadMeasurement(&temp, &hum);
    }

    int16_t ax = 0, ay = 0, az = 0;
    if (self->sc7a20h_) {
        self->sc7a20h_->ReadAcceleration(&ax, &ay, &az);
    }

    uint8_t light = 0;
    if (self->rp2040_) {
        light = self->rp2040_->GetLightIntensity();
    }

    char buf[200];
    snprintf(buf, sizeof(buf),
        "{\"temperature\":%.2f,\"humidity\":%.2f,\"light\":%d,"
        "\"ax\":%.2f,\"ay\":%.2f,\"az\":%.2f}",
        temp, hum, light,
        ax / 16384.0f, ay / 16384.0f, az / 16384.0f);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_send(req, buf, strlen(buf));
    return ESP_OK;
}

esp_err_t WebControl::ServoHandler(httpd_req_t* req) {
    auto* self = static_cast<WebControl*>(req->user_ctx);
    char buf[128];
    int len = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (len <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "No data");
        return ESP_FAIL;
    }
    buf[len] = 0;

    cJSON* json = cJSON_Parse(buf);
    if (!json) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid JSON");
        return ESP_FAIL;
    }

    int id = cJSON_GetObjectItem(json, "id")->valueint;
    int angle = cJSON_GetObjectItem(json, "angle")->valueint;
    cJSON_Delete(json);

    if (id < 1 || id > 17) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid servo id");
        return ESP_FAIL;
    }
    if (angle < 0) angle = 0;
    if (angle > 180) angle = 180;

    if (self->rp2040_) {
        self->rp2040_->SetServoAngle((uint8_t)id, (uint8_t)angle);
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_sendstr(req, "{\"ok\":true}");
    return ESP_OK;
}

esp_err_t WebControl::ServoAllHandler(httpd_req_t* req) {
    auto* self = static_cast<WebControl*>(req->user_ctx);
    char buf[64];
    int len = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (len <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "No data");
        return ESP_FAIL;
    }
    buf[len] = 0;

    cJSON* json = cJSON_Parse(buf);
    if (!json) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid JSON");
        return ESP_FAIL;
    }

    int angle = cJSON_GetObjectItem(json, "angle")->valueint;
    cJSON_Delete(json);

    if (angle < 0) angle = 0;
    if (angle > 180) angle = 180;

    if (self->rp2040_) {
        for (int i = 1; i <= 8; i++) {
            self->rp2040_->SetServoAngle((uint8_t)i, (uint8_t)angle);
        }
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_sendstr(req, "{\"ok\":true}");
    return ESP_OK;
}

esp_err_t WebControl::RgbHandler(httpd_req_t* req) {
    auto* self = static_cast<WebControl*>(req->user_ctx);
    char buf[64];
    int len = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (len <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "No data");
        return ESP_FAIL;
    }
    buf[len] = 0;

    cJSON* json = cJSON_Parse(buf);
    if (!json) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid JSON");
        return ESP_FAIL;
    }

    int r = cJSON_GetObjectItem(json, "r")->valueint;
    int g = cJSON_GetObjectItem(json, "g")->valueint;
    int b = cJSON_GetObjectItem(json, "b")->valueint;
    cJSON_Delete(json);

    if (self->rp2040_) {
        self->rp2040_->SetRGBColor((uint8_t)r, (uint8_t)g, (uint8_t)b);
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_sendstr(req, "{\"ok\":true}");
    return ESP_OK;
}
