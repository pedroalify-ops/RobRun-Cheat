#pragma once
#include <string>







namespace rr {




bool bootstrap(std::wstring& report);



const std::wstring& device_name();



int worker_main(const char* cmdline);



bool self_test(std::wstring& report);

} 
