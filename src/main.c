#include <zephyr/logging/log.h>
#include <zephyr/net/net_event.h>
#include <zephyr/net/wifi_mgmt.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <string.h>

LOG_MODULE_REGISTER(wifi_conn, LOG_LEVEL_INF);

#define WIFI_SSID "ubnt"
#define WIFI_PASSWORD "9999999999"
#define RECONNECT_DELAY_S 5  // 重連等待時間 (秒)

static struct net_mgmt_event_callback wifi_cb;
static bool is_connected = false;

// 定義重連工作
static struct k_work_delayable wifi_reconnect_work;

// Wi-Fi 重連工作函數
static void wifi_reconnect_work_handler(struct k_work *item) {
    LOG_INF("Wi-Fi disconnected. Attempting to reconnect...");
    
    int ret;
    struct net_if *iface = net_if_get_default();
    if (!iface) {
        LOG_ERR("No default network interface found.");
        return;
    }

    // 重複嘗試連線，直到成功
    if (!is_connected) {
        LOG_INF("Attempting to connect to Wi-Fi...");

        struct wifi_connect_req_params req_params = {
            .ssid = WIFI_SSID,
            .ssid_length = strlen(WIFI_SSID),
            .psk = WIFI_PASSWORD,
            .psk_length = strlen(WIFI_PASSWORD),
            .security = WIFI_SECURITY_TYPE_PSK,
            .timeout = 15,
        };
		ret = net_mgmt(NET_REQUEST_WIFI_CONNECT, iface, &req_params, sizeof(req_params));
        if (!ret) {
            // 連線請求成功發出，等待事件通知結果
            LOG_INF("Wi-Fi connect request sent. Waiting for connection...");
        } else {
            LOG_ERR("Failed to send Wi-Fi connect request. %d", ret);
            k_work_reschedule(&wifi_reconnect_work, K_MSEC(5000));
        }
    }
}

// 首次連線函數
static void wifi_connect(void) {
	int ret;
    struct net_if *iface = net_if_get_default();
    if (!iface) {
        LOG_ERR("No default network interface found.");
        return;
    }

    LOG_INF("Connecting to Wi-Fi: %s", WIFI_SSID);

    struct wifi_connect_req_params req_params = {
        .ssid = WIFI_SSID,
        .ssid_length = strlen(WIFI_SSID),
        .psk = WIFI_PASSWORD,
        .psk_length = strlen(WIFI_PASSWORD),
        .security = WIFI_SECURITY_TYPE_PSK,
        .timeout = 15,
    };
	ret = net_mgmt(NET_REQUEST_WIFI_CONNECT, iface, &req_params, sizeof(req_params));
    if (ret) {
        LOG_ERR("Failed to send initial Wi-Fi connect request. %d", ret);
    }
}

// Wi-Fi 事件回呼函數
static void wifi_event_handler(struct net_mgmt_event_callback *cb,
                               uint64_t mgmt_event,
                               struct net_if *iface)
{
    switch (mgmt_event) {
        case NET_EVENT_WIFI_CONNECT_RESULT:
            {
                const struct wifi_status *res = (const struct wifi_status *)cb->info;
                if (res->conn_status == WIFI_STATUS_CONN_SUCCESS) {
                    LOG_INF("Wi-Fi connection successful!");
                    is_connected = true;
                } else {
                    LOG_ERR("Wi-Fi connection failed with status %d", res->conn_status);
                    // 連線失敗，啟動重連工作
                    if (!is_connected) {
                		k_work_schedule(&wifi_reconnect_work, K_MSEC(5000));
                    }
                }
            }
            break;

        case NET_EVENT_WIFI_DISCONNECT_RESULT:
            {
                const struct wifi_status *res = (const struct wifi_status *)cb->info;
                LOG_INF("Wi-Fi disconnected. Reason: %d", res->disconn_reason);
                is_connected = false;
            	k_work_reschedule(&wifi_reconnect_work, K_MSEC(5000));
            }
            break;
        
        default:
            break;
    }
}

int main(void)
{
    // 初始化工作隊列
    k_work_init_delayable(&wifi_reconnect_work, wifi_reconnect_work_handler);

    // 註冊 Wi-Fi 事件回呼函數
    
    net_mgmt_init_event_callback(&wifi_cb, wifi_event_handler,
                                 NET_EVENT_WIFI_CONNECT_RESULT |
                                 NET_EVENT_WIFI_DISCONNECT_RESULT);
    net_mgmt_add_event_callback(&wifi_cb);

    // 進行首次 Wi-Fi 連線
    wifi_connect();


    while (true) {
    	k_msleep(500);
    }

    return 0;
}
