// Audited function bodies, not archive-wide hashes.
#pragma once
#include <array>
#include <cstdint>
namespace gcr::compat {
struct ScriptDependency { std::uint32_t entry; std::uint32_t script; const char* sha256; std::uint32_t bytes; };
inline constexpr std::array<ScriptDependency, 23> script_dependencies = {{
  {0xaee40f82u, 0x0f7e902cu, "d35f397f7728b537f4ff31d45b6bba98d8021247b3fb10a8623001300932456d", 14u}, // nullscript
  {0xaf2a87cdu, 0xf8ae4073u, "cced0cc137749392d6979f3fce4f427463b419cb38f03aa1065dd385c94fd4c5", 277u}, // 0xf8ae4073
  {0xaf2a87cdu, 0x3aeb7dcbu, "0f7766c7da8246fd426ed24b01036d5ac060c30b8b693b6a62c85e56f997e6ee", 273u}, // 0x3aeb7dcb
  {0xfac2360au, 0x7aad92adu, "7a4620451843e1ab9e2e89ced8f3f7755fe8e97f82db17325b64ce9df665f972", 73u}, // Is_ui_event_running
  {0xfac2360au, 0x8842aea9u, "212b96b6ea79218e27bbd8c6716a55a3fc26fb723756c82e82c1899d6ab0f275", 94u}, // ui_event_wait
  {0xfac2360au, 0x799238ecu, "a52d119a45ca752a6eabe15a444d207368ccca0af8ebd224380a4a963a25290e", 98u}, // ui_event_wait_spawned
  {0xfac2360au, 0xd26f2b38u, "1957518379a75f6f438a9645f84771b17c68f0b40324230d4d521013134e18dd", 75u}, // ui_event_wait_for_safe
  {0xfac2360au, 0x8c6bb4b0u, "d7480d21866f764528f49b9dffda701ab626a537e43fdcce2d003bcb4d2ae209", 68u}, // ui_event_get_top
  {0xfac2360au, 0x6017f1ccu, "2980609232f98c3506dba4a9595bd0b692ffdabbf0eb568fcb6fab7185bed4a2", 152u}, // ui_event
  {0xfac2360au, 0x2e86d939u, "b31ee624f5fc59bb58abbf298aef034a15576e97329961a362df5ee8c91f75f0", 169u}, // ui_event_block
  {0xfac2360au, 0x70e31a37u, "46c895cdaa890d254c53a8e6dd8b9a535a6ad61b4ecef2188982d1a3c7ae5e8f", 285u}, // ui_event_spawned
  {0x7f691848u, 0x12e0a4d6u, "d2f7408c3dbfc9d2e3f7ba2d59b9a2558e7faa4fb967bbe76065f28fbccbd887", 91u}, // disable_pause
  {0x7f691848u, 0xc86350beu, "8bdc3807ebb0b24db6cc5cbdb074e5c12e7aff9b9813bba115f7f2f3eaa1a186", 90u}, // enable_pause
  {0x7f691848u, 0xad45aa17u, "c6e1ee0a8c06f0b9cfa0a6ecece7923755d14d13fedd2cfe441d746f87eb6ac6", 363u}, // pausegh3
  {0x7f691848u, 0x6aaae6a2u, "0d95cde2cdc9121c1d361a14e1f28c2db9ca72c3f2c3e81c4b0cce6060ee516c", 161u}, // do_gh3_pause
  {0x7f691848u, 0xaf2c09e2u, "36ac21bf9fdfd7daf3a082cb98cf9e099a4b1004253c00a7872ac1fc1a2eabee", 564u}, // unpausegh3
  {0x7f691848u, 0x612a6208u, "88ac43bc6e88369b4262b16aab5a1a80baedcdaf8cbf20820664eb30cf71d4f3", 97u}, // do_gh3_unpause
  {0x89d5961du, 0xae7ee7a3u, "2e64f27e9da8eb0727eb274d224fde451c5cff589ac3bc842141983b0dbfe182", 1478u}, // create_popup_warning_menu
  {0x89d5961du, 0xdda5f123u, "8446cfbf01a1c23a632ab14ed36a942badf38927fac9700aab177b548724d8d7", 192u}, // create_popup_warning_menu_options
  {0x89d5961du, 0xa88dea1cu, "53b4f61d8c1af159eb683e47afa7a30a34f48796cf1d806bbeb4b2fa32f97e16", 858u}, // create_popup_warning_menu_option
  {0x89d5961du, 0xe8f07af7u, "04a915a3f6bf047d8403205f96c2242e835b8981c4e84c9742892ed44b6a353b", 900u}, // create_popup_warning_text
  {0x89d5961du, 0x4f4e9bfdu, "9ad4acc96a1a9aef12a8d151b53962c605126f111243fc39a172584a82f72a7c", 113u}, // destroy_popup_warning_menu
  {0xc27f31c0u, 0xd6521ceeu, "f36a30c1615cdca5d89d8949d9e5b0496b9ca7274923ad6f0d28fe2f339ad151", 157u}, // generic_event_back
}};
}
