set(entry main.cpp)
if(BW16_DIAGNOSTIC)
    set(entry diagnostic.cpp "../../ch340_transport.cpp")
endif()
idf_component_register(SRCS ${entry} "../../usb_serial_parser.cpp" "../../usb_session.cpp"
                       INCLUDE_DIRS "." "../.." PRIV_REQUIRES esp_driver_spi esp_driver_gpio esp_timer usb)
if(BW16_DIAGNOSTIC)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE BW16_USB_POC=1 BW16_STANDALONE_DIAGNOSTIC=1)
endif()
