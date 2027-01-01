cmake_minimum_required(VERSION 3.25)
project(SatisfactoryLabCore LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
  add_compile_options(/W4 /WX /utf-8 /permissive-)
else()
  add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()

set(CORE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/mod/FactoryLens/Source/FactoryLens/Core")
add_library(factory_lens_core STATIC "${CORE_DIR}/Diagnosis.cpp")
target_include_directories(factory_lens_core PUBLIC "${CORE_DIR}")

enable_testing()
add_executable(core_tests test/FactoryLens/Core/Diagnosis.test.cpp)
target_include_directories(core_tests PRIVATE test/support)
target_compile_definitions(core_tests PRIVATE CORE_SOURCE_DIR="${CORE_DIR}")
target_link_libraries(core_tests PRIVATE factory_lens_core)

add_test(NAME "all" COMMAND core_tests)
foreach(number RANGE 1 15)
  add_test(NAME "TC#${number}" COMMAND core_tests "TC#${number}")
endforeach()

set(ARCHITECT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/mod/FactoryArchitect/Source/FactoryArchitect/Core")
add_library(factory_architect_core STATIC "${ARCHITECT_DIR}/BeltRouter.cpp" "${ARCHITECT_DIR}/BuildingDesign.cpp" "${ARCHITECT_DIR}/FlowTree.cpp" "${ARCHITECT_DIR}/StackLayout.cpp" "${ARCHITECT_DIR}/BuildingShell.cpp" "${ARCHITECT_DIR}/Decoration.cpp" "${ARCHITECT_DIR}/Entrance.cpp" "${ARCHITECT_DIR}/Facade.cpp" "${ARCHITECT_DIR}/FactoryPlan.cpp" "${ARCHITECT_DIR}/Interior.cpp" "${ARCHITECT_DIR}/LinkShare.cpp" "${ARCHITECT_DIR}/LinkSplice.cpp" "${ARCHITECT_DIR}/MineLink.cpp" "${ARCHITECT_DIR}/NoticeQueue.cpp" "${ARCHITECT_DIR}/PipeLink.cpp" "${ARCHITECT_DIR}/ProductGroup.cpp" "${ARCHITECT_DIR}/ProductionBoost.cpp" "${ARCHITECT_DIR}/RailBranch.cpp" "${ARCHITECT_DIR}/RailPlan.cpp" "${ARCHITECT_DIR}/RecipeChoice.cpp" "${ARCHITECT_DIR}/RailSignal.cpp" "${ARCHITECT_DIR}/RawSupply.cpp" "${ARCHITECT_DIR}/RoadDeck.cpp" "${ARCHITECT_DIR}/RoadJunction.cpp" "${ARCHITECT_DIR}/RoadPlan.cpp" "${ARCHITECT_DIR}/SavedChoice.cpp" "${ARCHITECT_DIR}/SitePlacement.cpp" "${ARCHITECT_DIR}/StationPlan.cpp" "${ARCHITECT_DIR}/SupplyPlan.cpp" "${ARCHITECT_DIR}/UnlockSource.cpp" "${ARCHITECT_DIR}/WayDesign.cpp" "${ARCHITECT_DIR}/WireLink.cpp")
target_include_directories(factory_architect_core PUBLIC "${ARCHITECT_DIR}")
# 언리얼은 소스를 한 묶음으로 컴파일하므로 파일끼리 이름이 겹치면 여기서 먼저 실패하게 한다.
get_target_property(architect_sources factory_architect_core SOURCES)
add_library(factory_architect_unity OBJECT ${architect_sources})
set_target_properties(factory_architect_unity PROPERTIES UNITY_BUILD ON UNITY_BUILD_BATCH_SIZE 0)
add_executable(architect_tests test/FactoryArchitect/Core/FactoryPlan.test.cpp)
target_include_directories(architect_tests PRIVATE test/support)
target_link_libraries(architect_tests PRIVATE factory_architect_core)

add_test(NAME "architect all" COMMAND architect_tests)
foreach(number RANGE 23 40)
  add_test(NAME "TC#${number}" COMMAND architect_tests "TC#${number}")
endforeach()
foreach(number 381 98 99 100 103 104 105 106 107 110 112 113 114 115 118 119 120 126 127 137 138 143 146 147 149 150 175 177 195 264 265 301 302 318 320 328 330 334 335 340 341 346 347 362 365)
  add_test(NAME "TC#${number}" COMMAND architect_tests "TC#${number}")
endforeach()
foreach(number RANGE 53 55)
  add_test(NAME "TC#${number}" COMMAND architect_tests "TC#${number}")
endforeach()

add_executable(stack_tests test/FactoryArchitect/Core/StackLayout.test.cpp)
target_include_directories(stack_tests PRIVATE test/support)
target_link_libraries(stack_tests PRIVATE factory_architect_core)

foreach(number 591 592 593 594 595 596 597 598 599 600 601 602 604 607 608 609 610 612)
  add_test(NAME "TC#${number}" COMMAND stack_tests "TC#${number}")
endforeach()

add_executable(router_tests test/FactoryArchitect/Core/BeltRouter.test.cpp)
target_include_directories(router_tests PRIVATE test/support)
target_link_libraries(router_tests PRIVATE factory_architect_core)
add_test(NAME "TC#613" COMMAND router_tests "TC#613")

add_executable(group_tests test/FactoryArchitect/Core/ProductGroup.test.cpp)
target_include_directories(group_tests PRIVATE test/support)
target_link_libraries(group_tests PRIVATE factory_architect_core)

add_test(NAME "group all" COMMAND group_tests)
add_test(NAME "TC#322" COMMAND group_tests "TC#322")

add_executable(unlock_tests test/FactoryArchitect/Core/UnlockSource.test.cpp)
target_include_directories(unlock_tests PRIVATE test/support)
target_link_libraries(unlock_tests PRIVATE factory_architect_core)

add_test(NAME "unlock all" COMMAND unlock_tests)
foreach(number RANGE 324 326)
  add_test(NAME "TC#${number}" COMMAND unlock_tests "TC#${number}")
endforeach()

add_executable(design_tests test/FactoryArchitect/Core/BuildingDesign.test.cpp)
target_include_directories(design_tests PRIVATE test/support)
target_link_libraries(design_tests PRIVATE factory_architect_core)

add_test(NAME "design all" COMMAND design_tests)
foreach(number 73 74 75 76 77 78 117 133 153 154)
  add_test(NAME "TC#${number}" COMMAND design_tests "TC#${number}")
endforeach()

add_executable(decoration_tests test/FactoryArchitect/Core/Decoration.test.cpp)
target_include_directories(decoration_tests PRIVATE test/support)
target_link_libraries(decoration_tests PRIVATE factory_architect_core)

add_test(NAME "decoration all" COMMAND decoration_tests)
foreach(number 88 89 90 91 92 93 94 116 121 134 144 145 155 303 331 337 342 352 366 373)
  add_test(NAME "TC#${number}" COMMAND decoration_tests "TC#${number}")
endforeach()

add_executable(interior_tests test/FactoryArchitect/Core/Interior.test.cpp)
target_include_directories(interior_tests PRIVATE test/support)
target_link_libraries(interior_tests PRIVATE factory_architect_core)

add_test(NAME "interior all" COMMAND interior_tests)
foreach(number RANGE 516 521)
  add_test(NAME "TC#${number}" COMMAND interior_tests "TC#${number}")
endforeach()

add_executable(entrance_tests test/FactoryArchitect/Core/Entrance.test.cpp)
target_include_directories(entrance_tests PRIVATE test/support)
target_link_libraries(entrance_tests PRIVATE factory_architect_core)

add_test(NAME "entrance all" COMMAND entrance_tests)
foreach(number 525 526 527 528 529 543 551 552)
  add_test(NAME "TC#${number}" COMMAND entrance_tests "TC#${number}")
endforeach()

add_executable(site_tests test/FactoryArchitect/Core/SitePlacement.test.cpp)
target_include_directories(site_tests PRIVATE test/support)
target_link_libraries(site_tests PRIVATE factory_architect_core)

add_test(NAME "site all" COMMAND site_tests)
foreach(number 60 61 62 63 64 65 66 68 69 70 71 129 132)
  add_test(NAME "TC#${number}" COMMAND site_tests "TC#${number}")
endforeach()

add_executable(rail_tests test/FactoryArchitect/Core/RailPlan.test.cpp)
target_include_directories(rail_tests PRIVATE test/support)
target_link_libraries(rail_tests PRIVATE factory_architect_core)

add_test(NAME "rail all" COMMAND rail_tests)
foreach(number 166 167 168 169 170 171 194 255 256)
  add_test(NAME "TC#${number}" COMMAND rail_tests "TC#${number}")
endforeach()

add_executable(signal_tests test/FactoryArchitect/Core/RailSignal.test.cpp)
target_include_directories(signal_tests PRIVATE test/support)
target_link_libraries(signal_tests PRIVATE factory_architect_core)

add_test(NAME "signal all" COMMAND signal_tests)
foreach(number 248 249 250 251 252 253 258 259 260)
  add_test(NAME "TC#${number}" COMMAND signal_tests "TC#${number}")
endforeach()

add_executable(power_tests test/FactoryArchitect/Core/PowerPlant.test.cpp)
target_include_directories(power_tests PRIVATE test/support)
target_link_libraries(power_tests PRIVATE factory_architect_core)

add_test(NAME "power all" COMMAND power_tests)
foreach(number 180 181 182 183 184 185 186 187 188 189 193 354 355 356 357 358 359 374 375 376 377 378 480 481 482 483 484 505 506 507 508 509 510 515 557 558 559 560)
  add_test(NAME "TC#${number}" COMMAND power_tests "TC#${number}")
endforeach()

add_executable(platform_tests test/FactoryArchitect/Core/Deck.test.cpp)
target_include_directories(platform_tests PRIVATE test/support)
target_link_libraries(platform_tests PRIVATE factory_architect_core)

add_test(NAME "platform all" COMMAND platform_tests)
foreach(number RANGE 568 579)
  add_test(NAME "TC#${number}" COMMAND platform_tests "TC#${number}")
endforeach()
foreach(number RANGE 583 586)
  add_test(NAME "TC#${number}" COMMAND platform_tests "TC#${number}")
endforeach()

add_executable(storage_tests test/FactoryArchitect/Core/Storage.test.cpp)
target_include_directories(storage_tests PRIVATE test/support)
target_link_libraries(storage_tests PRIVATE factory_architect_core)

add_test(NAME "storage all" COMMAND storage_tests)
foreach(number RANGE 492 501)
  add_test(NAME "TC#${number}" COMMAND storage_tests "TC#${number}")
endforeach()

add_executable(road_tests test/FactoryArchitect/Core/RoadPlan.test.cpp)
target_include_directories(road_tests PRIVATE test/support)
target_link_libraries(road_tests PRIVATE factory_architect_core)

add_test(NAME "road all" COMMAND road_tests)
foreach(number RANGE 158 162)
  add_test(NAME "TC#${number}" COMMAND road_tests "TC#${number}")
endforeach()

add_executable(deck_tests test/FactoryArchitect/Core/RoadDeck.test.cpp)
target_include_directories(deck_tests PRIVATE test/support)
target_link_libraries(deck_tests PRIVATE factory_architect_core)

add_test(NAME "deck all" COMMAND deck_tests)
foreach(number 534 535 536 537 538 539 540 542)
  add_test(NAME "TC#${number}" COMMAND deck_tests "TC#${number}")
endforeach()

add_executable(rail_bed_tests test/FactoryArchitect/Core/RailBed.test.cpp)
target_include_directories(rail_bed_tests PRIVATE test/support)
target_link_libraries(rail_bed_tests PRIVATE factory_architect_core)

add_test(NAME "rail bed all" COMMAND rail_bed_tests)
foreach(number 544 545 546 547 548 550)
  add_test(NAME "TC#${number}" COMMAND rail_bed_tests "TC#${number}")
endforeach()

add_executable(junction_tests test/FactoryArchitect/Core/RoadJunction.test.cpp)
target_include_directories(junction_tests PRIVATE test/support)
target_link_libraries(junction_tests PRIVATE factory_architect_core)

add_test(NAME "junction all" COMMAND junction_tests)
foreach(number 207 208 209 210 213)
  add_test(NAME "TC#${number}" COMMAND junction_tests "TC#${number}")
endforeach()

add_executable(branch_tests test/FactoryArchitect/Core/RailBranch.test.cpp)
target_include_directories(branch_tests PRIVATE test/support)
target_link_libraries(branch_tests PRIVATE factory_architect_core)

add_test(NAME "branch all" COMMAND branch_tests)
foreach(number 216 217)
  add_test(NAME "TC#${number}" COMMAND branch_tests "TC#${number}")
endforeach()

add_executable(station_tests test/FactoryArchitect/Core/StationPlan.test.cpp)
target_include_directories(station_tests PRIVATE test/support)
target_link_libraries(station_tests PRIVATE factory_architect_core)

add_test(NAME "station all" COMMAND station_tests)
foreach(number 220 221 222 223 227 229 230 231 232 233 234 235 239 240 241 242 243 244 245 382)
  add_test(NAME "TC#${number}" COMMAND station_tests "TC#${number}")
endforeach()

add_executable(way_tests test/FactoryArchitect/Core/WayDesign.test.cpp)
target_include_directories(way_tests PRIVATE test/support)
target_link_libraries(way_tests PRIVATE factory_architect_core)

add_test(NAME "way all" COMMAND way_tests)
foreach(number RANGE 196 203)
  add_test(NAME "TC#${number}" COMMAND way_tests "TC#${number}")
endforeach()

add_executable(choice_tests test/FactoryArchitect/Core/SavedChoice.test.cpp)
target_include_directories(choice_tests PRIVATE test/support)
target_link_libraries(choice_tests PRIVATE factory_architect_core)

add_test(NAME "choice all" COMMAND choice_tests)
foreach(number 139 140 141 272 280 313 522 530)
  add_test(NAME "TC#${number}" COMMAND choice_tests "TC#${number}")
endforeach()

add_executable(recipe_tests test/FactoryArchitect/Core/RecipeChoice.test.cpp)
target_include_directories(recipe_tests PRIVATE test/support)
target_link_libraries(recipe_tests PRIVATE factory_architect_core)

add_test(NAME "recipe all" COMMAND recipe_tests)
foreach(number 267 268 269 270 271 307 308 311 312 316 350 351)
  add_test(NAME "TC#${number}" COMMAND recipe_tests "TC#${number}")
endforeach()

add_executable(boost_tests test/FactoryArchitect/Core/ProductionBoost.test.cpp)
target_include_directories(boost_tests PRIVATE test/support)
target_link_libraries(boost_tests PRIVATE factory_architect_core)

add_test(NAME "boost all" COMMAND boost_tests)
foreach(number RANGE 275 279)
  add_test(NAME "TC#${number}" COMMAND boost_tests "TC#${number}")
endforeach()

add_executable(supply_tests test/FactoryArchitect/Core/RawSupply.test.cpp)
target_include_directories(supply_tests PRIVATE test/support)
target_link_libraries(supply_tests PRIVATE factory_architect_core)

add_test(NAME "supply all" COMMAND supply_tests)
foreach(number 283 284 285 385 386)
  add_test(NAME "TC#${number}" COMMAND supply_tests "TC#${number}")
endforeach()

add_executable(mine_tests test/FactoryArchitect/Core/MineLink.test.cpp)
target_include_directories(mine_tests PRIVATE test/support)
target_link_libraries(mine_tests PRIVATE factory_architect_core)

add_test(NAME "mine all" COMMAND mine_tests)
foreach(number 287 288 289 290 291 292 369 370 371 422 423)
  add_test(NAME "TC#${number}" COMMAND mine_tests "TC#${number}")
endforeach()

add_executable(pipe_tests test/FactoryArchitect/Core/PipeLink.test.cpp)
target_include_directories(pipe_tests PRIVATE test/support)
target_link_libraries(pipe_tests PRIVATE factory_architect_core)

add_test(NAME "pipe all" COMMAND pipe_tests)
foreach(number 389 390)
  add_test(NAME "TC#${number}" COMMAND pipe_tests "TC#${number}")
endforeach()

add_executable(wire_tests test/FactoryArchitect/Core/WireLink.test.cpp)
target_include_directories(wire_tests PRIVATE test/support)
target_link_libraries(wire_tests PRIVATE factory_architect_core)

add_test(NAME "wire all" COMMAND wire_tests)
foreach(number 393 394)
  add_test(NAME "TC#${number}" COMMAND wire_tests "TC#${number}")
endforeach()

add_executable(share_tests test/FactoryArchitect/Core/LinkShare.test.cpp)
target_include_directories(share_tests PRIVATE test/support)
target_link_libraries(share_tests PRIVATE factory_architect_core)

add_executable(splice_tests test/FactoryArchitect/Core/LinkSplice.test.cpp)
target_include_directories(splice_tests PRIVATE test/support)
target_link_libraries(splice_tests PRIVATE factory_architect_core)

add_test(NAME "splice all" COMMAND splice_tests)
foreach(number RANGE 415 420)
  add_test(NAME "TC#${number}" COMMAND splice_tests "TC#${number}")
endforeach()

add_test(NAME "share all" COMMAND share_tests)
foreach(number RANGE 295 298)
  add_test(NAME "TC#${number}" COMMAND share_tests "TC#${number}")
endforeach()

add_executable(notice_tests test/FactoryArchitect/Core/NoticeQueue.test.cpp)
target_include_directories(notice_tests PRIVATE test/support)
target_link_libraries(notice_tests PRIVATE factory_architect_core)

add_test(NAME "notice all" COMMAND notice_tests)
foreach(number RANGE 80 83)
  add_test(NAME "TC#${number}" COMMAND notice_tests "TC#${number}")
endforeach()

add_executable(plan_tests test/FactoryArchitect/Core/SupplyPlan.test.cpp)
target_include_directories(plan_tests PRIVATE test/support)
target_link_libraries(plan_tests PRIVATE factory_architect_core)

add_test(NAME "supply plan all" COMMAND plan_tests)
foreach(number RANGE 397 403)
  add_test(NAME "TC#${number}" COMMAND plan_tests "TC#${number}")
endforeach()
add_test(NAME "TC#485" COMMAND plan_tests "TC#485")
add_test(NAME "TC#561" COMMAND plan_tests "TC#561")
add_test(NAME "TC#511" COMMAND plan_tests "TC#511")
add_test(NAME "TC#512" COMMAND plan_tests "TC#512")
