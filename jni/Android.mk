LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_MODULE    := CopArmor_64
LOCAL_SRC_FILES := main.cpp
LOCAL_C_INCLUDES += $(LOCAL_PATH)/..
LOCAL_CFLAGS    += -O2 -fvisibility=hidden -Wno-misleading-indentation
LOCAL_CPPFLAGS  += -std=c++17
LOCAL_LDLIBS    += -llog -ldl
include $(BUILD_SHARED_LIBRARY)
