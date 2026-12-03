#include <assert.h>

#include "actuator.h"

typedef struct {
    unsigned init_count;
    unsigned enable_count;
    unsigned stop_count;
    unsigned target_count;
    ErrorCode_t fail_on;
    bool stop_fails;
    bool target_fails;
} FakeDriver_t;

static ErrorCode_t fake_init(void *context)
{
    FakeDriver_t *driver = context;
    ++driver->init_count;
    return driver->fail_on == ERROR_NOT_READY ? ERROR_NOT_READY : ERROR_NONE;
}

static ErrorCode_t fake_enable(void *context)
{
    FakeDriver_t *driver = context;
    ++driver->enable_count;
    return driver->fail_on == ERROR_HARDWARE ? ERROR_HARDWARE : ERROR_NONE;
}

static ErrorCode_t fake_stop(void *context)
{
    FakeDriver_t *driver = context;
    ++driver->stop_count;
    return driver->stop_fails ? ERROR_HARDWARE : ERROR_NONE;
}

static ErrorCode_t fake_set_target(void *context, const void *target, size_t size)
{
    FakeDriver_t *driver = context;
    assert(target != NULL);
    assert(size > 0U);
    ++driver->target_count;
    return driver->target_fails ? ERROR_HARDWARE : ERROR_NONE;
}

static const ActuatorOps_t fake_ops = {
    fake_init, fake_enable, fake_stop, fake_set_target
};

static void test_lifecycle_and_authorization(void)
{
    FakeDriver_t driver = {0U};
    Actuator_t actuator = {0};
    int target = 12;

    assert(Actuator_Init(NULL, &fake_ops, &driver) == ERROR_INVALID_ARGUMENT);
    ActuatorOps_t incomplete_ops = fake_ops;
    incomplete_ops.stop = NULL;
    assert(Actuator_Init(&actuator, &incomplete_ops, &driver) == ERROR_INVALID_ARGUMENT);
    assert(driver.init_count == 0U);
    assert(Actuator_Init(&actuator, &fake_ops, &driver) == ERROR_NONE);
    assert(driver.init_count == 1U && driver.stop_count == 1U);
    assert(actuator.state == ACTUATOR_DISABLED);
    assert(Actuator_Init(&actuator, &fake_ops, &driver) == ERROR_INVALID_STATE);
    assert(Actuator_Enable(&actuator, false) == ERROR_NOT_READY);
    assert(driver.enable_count == 0U);
    assert(Actuator_SetTarget(&actuator, &target, sizeof(target)) == ERROR_INVALID_STATE);
    assert(Actuator_SetTarget(&actuator, NULL, sizeof(target)) == ERROR_INVALID_ARGUMENT);
    assert(Actuator_SetTarget(&actuator, &target, 0U) == ERROR_INVALID_ARGUMENT);
    assert(Actuator_Enable(&actuator, true) == ERROR_NONE);
    assert(Actuator_SetTarget(&actuator, &target, sizeof(target)) == ERROR_NONE);
    assert(driver.target_count == 1U);
    assert(Actuator_Stop(&actuator) == ERROR_NONE);
    assert(Actuator_Stop(&actuator) == ERROR_NONE);
    assert(actuator.state == ACTUATOR_DISABLED);
}

static void test_driver_fault_is_latched(void)
{
    FakeDriver_t driver = {0U};
    Actuator_t actuator = {0};
    int target = 1;

    assert(Actuator_Init(&actuator, &fake_ops, &driver) == ERROR_NONE);
    driver.fail_on = ERROR_HARDWARE;
    assert(Actuator_Enable(&actuator, true) == ERROR_HARDWARE);
    assert(actuator.state == ACTUATOR_FAULT);
    assert(driver.stop_count == 2U);
    assert(Actuator_Enable(&actuator, true) == ERROR_INVALID_STATE);
    assert(Actuator_SetTarget(&actuator, &target, sizeof(target)) == ERROR_INVALID_STATE);
    assert(Actuator_Stop(&actuator) == ERROR_NONE);
    assert(actuator.state == ACTUATOR_FAULT);

    FakeDriver_t init_driver = {.fail_on = ERROR_NOT_READY};
    Actuator_t init_failure = {0};
    assert(Actuator_Init(&init_failure, &fake_ops, &init_driver) == ERROR_NOT_READY);
    assert(init_failure.state == ACTUATOR_FAULT);
    assert(init_driver.stop_count == 1U);
}

static void test_target_and_stop_failure(void)
{
    FakeDriver_t driver = {0};
    Actuator_t actuator = {0};
    int target = 42;

    assert(Actuator_Init(&actuator, &fake_ops, &driver) == ERROR_NONE);
    assert(Actuator_Enable(&actuator, true) == ERROR_NONE);
    driver.target_fails = true;
    assert(Actuator_SetTarget(&actuator, &target, sizeof(target)) == ERROR_HARDWARE);
    assert(actuator.state == ACTUATOR_FAULT);
    assert(driver.stop_count == 2U);
    driver.stop_fails = true;
    assert(Actuator_Stop(&actuator) == ERROR_HARDWARE);
    driver.stop_fails = false;
    assert(Actuator_Stop(&actuator) == ERROR_NONE);
    assert(actuator.state == ACTUATOR_FAULT);
}

int main(void)
{
    test_lifecycle_and_authorization();
    test_driver_fault_is_latched();
    test_target_and_stop_failure();
    return 0;
}
