#include <assert.h>
#include <string.h>

#include "app.h"
#include "app_config.h"
#include "bsp_pwm.h"
#include "bsp_time.h"

/* 测试替身只模拟时间和关闭请求结果，不验证 HAL 和真实 PWM。 */
static TimeMs_t s_now;
static unsigned s_disable_count;
static ErrorCode_t s_disable_result;

TimeMs_t Bsp_Time_NowMs(void)
{
    return s_now;
}

ErrorCode_t Bsp_Pwm_DisableAll(void)
{
    ++s_disable_count;
    return s_disable_result;
}

static void test_normal(void)
{
    assert(App_Get_State() == APP_STATE_INIT);
    assert(App_Request_Start() == ERROR_INVALID_STATE);
    App_Loop();
    assert(s_disable_count == 0U);

    assert(App_Init() == ERROR_NONE);
    assert(s_disable_count == 1U);
    assert(App_Get_State() == APP_STATE_IDLE);
    assert(App_Get_Fault() == ERROR_NONE);
    assert(App_Init() == ERROR_INVALID_STATE);
    assert(App_Request_Prepare() == ERROR_NOT_READY);
    assert(App_Request_Start() == ERROR_INVALID_STATE);
    assert(App_Get_State() == APP_STATE_IDLE);

    s_now = APP_STATE_UPDATE_PERIOD_MS - 1U;
    App_Loop();
    assert(s_disable_count == 1U);
    ++s_now;
    App_Loop();
    assert(s_disable_count == 2U);
    assert(App_Request_Stop() == ERROR_NONE);
    assert(s_disable_count == 3U);
    assert(App_Get_State() == APP_STATE_IDLE);
}

static void test_init_failure(void)
{
    s_disable_result = ERROR_HARDWARE;
    assert(App_Init() == ERROR_HARDWARE);
    assert(App_Get_State() == APP_STATE_ERROR);
    assert(App_Get_Fault() == ERROR_HARDWARE);
    assert(s_disable_count == 2U);

    s_disable_result = ERROR_NONE;
    App_Loop();
    assert(s_disable_count == 3U);
    assert(App_Init() == ERROR_HARDWARE);
    assert(App_Request_Prepare() == ERROR_INVALID_STATE);
    assert(App_Get_State() == APP_STATE_ERROR);
}

static void test_loop_failure(void)
{
    assert(App_Init() == ERROR_NONE);
    s_disable_result = ERROR_HARDWARE;
    s_now = APP_STATE_UPDATE_PERIOD_MS;
    App_Loop();
    assert(App_Get_State() == APP_STATE_ERROR);
    assert(App_Get_Fault() == ERROR_HARDWARE);

    s_disable_result = ERROR_NONE;
    unsigned previous_count = s_disable_count;
    s_now += APP_STATE_UPDATE_PERIOD_MS;
    App_Loop();
    assert(s_disable_count == previous_count + 1U);
    assert(App_Request_Stop() == ERROR_INVALID_STATE);
    assert(App_Get_State() == APP_STATE_ERROR);
    assert(App_Init() == ERROR_HARDWARE);
}

static void test_early_fault(void)
{
    App_Fault_Handler(ERROR_NONE);
    assert(App_Get_Fault() == ERROR_INVALID_ARGUMENT);
    assert(App_Get_State() == APP_STATE_ERROR);
    assert(s_disable_count == 1U);
    App_Fault_Handler(ERROR_HARDWARE);
    assert(App_Get_Fault() == ERROR_INVALID_ARGUMENT);
    assert(s_disable_count == 2U);
    assert(App_Init() == ERROR_INVALID_ARGUMENT);
    assert(App_Request_Start() == ERROR_INVALID_STATE);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    if (strcmp(argv[1], "normal") == 0) {
        test_normal();
    } else if (strcmp(argv[1], "init_failure") == 0) {
        test_init_failure();
    } else if (strcmp(argv[1], "loop_failure") == 0) {
        test_loop_failure();
    } else if (strcmp(argv[1], "early_fault") == 0) {
        test_early_fault();
    } else {
        assert(false);
    }
    return 0;
}
