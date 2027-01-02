find_package(discord_partner_sdk REQUIRED CONFIG)

add_library(xelo_discord SHARED XeloDiscord.cpp)
target_compile_features(xelo_discord PRIVATE cxx_std_20)
target_link_libraries(xelo_discord PRIVATE
    discord_partner_sdk::discord_partner_sdk
    log
)
