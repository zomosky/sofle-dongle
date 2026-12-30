target_include_directories(app PRIVATE include)

if(CONFIG_SOFLE_POWER_SAFE_RGB)
    target_sources(app PRIVATE src/sofle_rgb_engine.c)
endif()

if(CONFIG_SOFLE_OLED_HUB)
    target_sources(app PRIVATE src/sofle_oled_screen.c)
endif()

if(CONFIG_SOFLE_DONGLE_HUB)
    target_sources(app PRIVATE
        src/sofle_dongle_art.c
        src/sofle_dongle_hub.c
        src/sofle_dongle_led.c
        src/sofle_dongle_screen.c
        src/sofle_font_wpm28.c
    )
    target_sources_ifdef(CONFIG_SOFLE_DONGLE_EXT_FONT app PRIVATE
        src/sofle_ext_font.c
    )
    target_sources_ifdef(CONFIG_SOFLE_DONGLE_VIBE_LINK app PRIVATE
        src/sofle_vibe_link.c
    )
endif()
