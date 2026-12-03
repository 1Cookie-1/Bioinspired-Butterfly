#include "test_framework.h"
#include "actuator.h"

static int inits, enables, stops, targets;
static ErrorCode_e init_result, enable_result, stop_result, target_result;
static int32_t last_target;
static ErrorCode_e fake_init(void *cfg) { TEST_ASSERT(cfg == NULL); ++inits; return init_result; }
static ErrorCode_e fake_enable(void) { ++enables; return enable_result; }
static ErrorCode_e fake_stop(void) { ++stops; return stop_result; }
static ErrorCode_e fake_target(int32_t t) { ++targets; last_target=t; return target_result; }

static void register_local(void)
{
    Actuator_Driver_t d = {fake_init, fake_enable, fake_stop, fake_target};
    TEST_ASSERT_EQ_INT(Actuator_Register(ACTUATOR_TYPE_MOTOR, &d), ERR_OK);
    /* Change descriptor after registration; dispatch must use its own copy. */
    d.init=NULL; d.enable=NULL; d.stop=NULL; d.set_target=NULL;
}
static void validate(void)
{
    Actuator_Driver_t d={0};
    TEST_ASSERT_EQ_INT(Actuator_Register(ACTUATOR_TYPE_NONE,&d), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Actuator_Register((Actuator_Type_e)-1,&d), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Actuator_Register(ACTUATOR_TYPE_COUNT,&d), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Actuator_Register(ACTUATOR_TYPE_MOTOR,NULL), ERR_NULL_PTR);
    TEST_ASSERT_EQ_INT(Actuator_Enable((Actuator_Type_e)-1), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Actuator_Init(ACTUATOR_TYPE_SERVO,NULL), ERR_NOT_FOUND);
    TEST_ASSERT_EQ_INT(Actuator_Enable(ACTUATOR_TYPE_SERVO), ERR_NOT_FOUND);
    TEST_ASSERT_EQ_INT(Actuator_Stop(ACTUATOR_TYPE_SERVO), ERR_NOT_FOUND);
    TEST_ASSERT_EQ_INT(Actuator_SetTarget(ACTUATOR_TYPE_SERVO,0), ERR_NOT_FOUND);
}
static void normal(void)
{
    validate();
    register_local();
    Actuator_Driver_t d={0};
    TEST_ASSERT_EQ_INT(Actuator_Register(ACTUATOR_TYPE_MOTOR,&d), ERR_BUSY);
    TEST_ASSERT_EQ_INT(Actuator_Enable(ACTUATOR_TYPE_MOTOR), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Actuator_SetEnableAuthorized(true), ERR_OK);
    TEST_ASSERT_EQ_INT(Actuator_Enable(ACTUATOR_TYPE_MOTOR), ERR_INVALID_STATE); /* still uninitialized */
    TEST_ASSERT_EQ_INT(Actuator_Stop(ACTUATOR_TYPE_MOTOR), ERR_OK); /* stop allowed before init */
    TEST_ASSERT_EQ_INT(Actuator_Init(ACTUATOR_TYPE_MOTOR,NULL), ERR_OK);
    TEST_ASSERT_EQ_INT(inits, 1);
    TEST_ASSERT_EQ_INT(Actuator_Init(ACTUATOR_TYPE_MOTOR,NULL), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Actuator_SetEnableAuthorized(false), ERR_OK);
    TEST_ASSERT_EQ_INT(Actuator_Enable(ACTUATOR_TYPE_MOTOR), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Actuator_SetEnableAuthorized(true), ERR_OK);
    TEST_ASSERT_EQ_INT(Actuator_Enable(ACTUATOR_TYPE_MOTOR), ERR_OK);
    TEST_ASSERT_EQ_INT(Actuator_Enable(ACTUATOR_TYPE_MOTOR), ERR_OK);
    TEST_ASSERT_EQ_INT(enables, 1);
    TEST_ASSERT_EQ_INT(Actuator_SetTarget(ACTUATOR_TYPE_MOTOR,1234), ERR_OK);
    TEST_ASSERT_EQ_INT(last_target, 1234);
    TEST_ASSERT_EQ_INT(targets, 1);
    TEST_ASSERT_EQ_INT(Actuator_SetEnableAuthorized(false), ERR_OK);
    TEST_ASSERT_EQ_INT(stops, 2);
    TEST_ASSERT_EQ_INT(Actuator_SetTarget(ACTUATOR_TYPE_MOTOR,0), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Actuator_Stop(ACTUATOR_TYPE_MOTOR), ERR_OK);
    TEST_ASSERT_EQ_INT(Actuator_GetFault(), ERR_OK);
}
static void missing(void)
{
    Actuator_Driver_t d={0};
    TEST_ASSERT_EQ_INT(Actuator_Register(ACTUATOR_TYPE_MOTOR,&d), ERR_OK);
    TEST_ASSERT_EQ_INT(Actuator_Init(ACTUATOR_TYPE_MOTOR,NULL), ERR_NOT_SUPPORTED);
    TEST_ASSERT_EQ_INT(Actuator_Enable(ACTUATOR_TYPE_MOTOR), ERR_NOT_SUPPORTED);
    TEST_ASSERT_EQ_INT(Actuator_Stop(ACTUATOR_TYPE_MOTOR), ERR_NOT_SUPPORTED);
    TEST_ASSERT_EQ_INT(Actuator_SetTarget(ACTUATOR_TYPE_MOTOR,0), ERR_NOT_SUPPORTED);
    TEST_ASSERT_EQ_INT(Actuator_LatchFault(ERR_TIMEOUT), ERR_NOT_SUPPORTED);
    TEST_ASSERT_EQ_INT(Actuator_GetFault(), ERR_TIMEOUT);
}
static void failure(const char *which)
{
    register_local();
    if (strcmp(which,"init_failure")==0) {
        init_result=ERR_HW_FAULT;
        TEST_ASSERT_EQ_INT(Actuator_Init(ACTUATOR_TYPE_MOTOR,NULL), ERR_HW_FAULT);
        TEST_ASSERT_EQ_INT(stops, 1);
    } else {
        TEST_ASSERT_EQ_INT(Actuator_Init(ACTUATOR_TYPE_MOTOR,NULL), ERR_OK);
        TEST_ASSERT_EQ_INT(Actuator_SetEnableAuthorized(true), ERR_OK);
        if (strcmp(which,"enable_failure")==0) {
            enable_result=ERR_HW_FAULT;
            TEST_ASSERT_EQ_INT(Actuator_Enable(ACTUATOR_TYPE_MOTOR), ERR_HW_FAULT);
        } else {
            TEST_ASSERT_EQ_INT(Actuator_Enable(ACTUATOR_TYPE_MOTOR), ERR_OK);
        }
        if (strcmp(which,"stop_failure")==0) {
            stop_result=ERR_HW_FAULT;
            TEST_ASSERT_EQ_INT(Actuator_Stop(ACTUATOR_TYPE_MOTOR), ERR_HW_FAULT);
        } else if (strcmp(which,"target_failure")==0) {
            target_result=ERR_HW_FAULT;
            TEST_ASSERT_EQ_INT(Actuator_SetTarget(ACTUATOR_TYPE_MOTOR,1), ERR_HW_FAULT);
        }
    }
    TEST_ASSERT_EQ_INT(Actuator_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(Actuator_Enable(ACTUATOR_TYPE_MOTOR), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Actuator_SetEnableAuthorized(true), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Actuator_Init(ACTUATOR_TYPE_MOTOR,NULL), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Actuator_SetTarget(ACTUATOR_TYPE_MOTOR,1), ERR_INVALID_STATE);
}
static void fault(void)
{
    register_local();
    Actuator_Driver_t d={fake_init,fake_enable,fake_stop,fake_target};
    TEST_ASSERT_EQ_INT(Actuator_Register(ACTUATOR_TYPE_SERVO,&d), ERR_OK);
    stop_result=ERR_HW_FAULT;
    TEST_ASSERT_EQ_INT(Actuator_LatchFault(ERR_TIMEOUT), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(stops, 2); /* do not skip the second driver on error */
    TEST_ASSERT_EQ_INT(Actuator_LatchFault(ERR_BUSY), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(Actuator_GetFault(), ERR_TIMEOUT);
    TEST_ASSERT_EQ_INT(Actuator_SetEnableAuthorized(true), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Actuator_Enable(ACTUATOR_TYPE_MOTOR), ERR_INVALID_STATE);
}
int main(int argc,char **argv)
{
    if (argc!=2) { TEST_ASSERT(false); TEST_SUMMARY(); }
    if (strcmp(argv[1],"normal")==0) { normal(); }
    else if (strcmp(argv[1],"missing")==0) { missing(); }
    else if (strcmp(argv[1],"fault")==0) { fault(); }
    else { failure(argv[1]); }
    TEST_SUMMARY();
}
