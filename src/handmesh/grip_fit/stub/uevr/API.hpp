#pragma once
#include <string_view>
#include <vector>
#include <cstdint>
typedef void* UEVR_ActionHandle; typedef void* UEVR_InputSourceHandle;
namespace uevr { namespace API {
struct VR { static UEVR_ActionHandle get_action_handle(const char*){return nullptr;} static bool is_action_active_any_joystick(UEVR_ActionHandle){return false;} static bool is_action_active(UEVR_ActionHandle,UEVR_InputSourceHandle){return false;} static UEVR_InputSourceHandle get_left_joystick_source(){return nullptr;} static UEVR_InputSourceHandle get_right_joystick_source(){return nullptr;} };
struct FProperty { int32_t get_offset() const { return 0; } };
struct UFunction { FProperty* find_property(std::wstring_view) const { return nullptr; } int32_t get_properties_size() const { return 0; } };
struct UClass; struct UObject { UClass* get_class() const { return nullptr; } template<class T> T* get_property_data(std::wstring_view) const { return nullptr; } void process_event(UFunction*, void*) {} };
struct UClass : UObject { UFunction* find_function(std::wstring_view) const { return nullptr; } std::vector<UObject*> get_objects_matching() const { return {}; } };
struct UObjectHook { static bool exists(UObject*) { return true; } };
struct Api { template<class T> T* find_uobject(std::wstring_view) { return nullptr; } };
inline Api* get() { static Api a; return &a; }
}}
using namespace uevr;
