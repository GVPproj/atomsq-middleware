set(app_name "ATOM SQ Middleware")
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET OR CMAKE_OSX_DEPLOYMENT_TARGET VERSION_LESS 13)
  message(FATAL_ERROR "Set -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 or newer for ${app_name}.app")
endif()

add_library(sq_bridge STATIC Engine.mm)
target_compile_options(sq_bridge PRIVATE -fobjc-arc)
target_link_libraries(sq_bridge PUBLIC sq_player)

# Unlike clang, swiftc accepts only one -target. Link each slice against
# the same (possibly universal) C++ libraries, then sign the finished bundle.
set(architectures "${CMAKE_OSX_ARCHITECTURES}")
if(NOT architectures)
  set(architectures "${CMAKE_SYSTEM_PROCESSOR}")
endif()
foreach(arch IN LISTS architectures)
  add_executable(menu-${arch} App.swift MenuPanel.swift)
  set_target_properties(menu-${arch} PROPERTIES Swift_MODULE_NAME ${PROJECT_NAME} OSX_ARCHITECTURES "${arch}"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/${arch}")
  target_compile_options(menu-${arch} PRIVATE -target "${arch}-apple-macosx${CMAKE_OSX_DEPLOYMENT_TARGET}"
    -import-objc-header "${CMAKE_CURRENT_SOURCE_DIR}/Engine.h")
  target_link_libraries(menu-${arch} PRIVATE sq_bridge "-lc++")
  list(APPEND slices "$<TARGET_FILE:menu-${arch}>")
endforeach()

set(resources "${CMAKE_CURRENT_SOURCE_DIR}/${PROJECT_NAME}.icns" "${PROJECT_SOURCE_DIR}/LICENSE")
set(bundle "${CMAKE_CURRENT_BINARY_DIR}/${app_name}.app")
configure_file(Info.plist.in Info.plist @ONLY)
add_custom_command(OUTPUT "${bundle}/Contents/MacOS/${app_name}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${bundle}/Contents/MacOS" "${bundle}/Contents/Resources"
  COMMAND lipo -create ${slices} -output "${bundle}/Contents/MacOS/${app_name}"
  COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_BINARY_DIR}/Info.plist" "${bundle}/Contents/"
  COMMAND ${CMAKE_COMMAND} -E copy ${resources} "${bundle}/Contents/Resources/"
  COMMAND codesign --force --sign - "${bundle}"
  DEPENDS ${slices} "${CMAKE_CURRENT_BINARY_DIR}/Info.plist" ${resources} VERBATIM)
add_custom_target(sq-app ALL DEPENDS "${bundle}/Contents/MacOS/${app_name}")

set(stage "${CMAKE_CURRENT_BINARY_DIR}/disk")
add_custom_target(sq-dmg
  COMMAND ${CMAKE_COMMAND} -E rm -rf "${stage}"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${bundle}" "${stage}/${app_name}.app"
  COMMAND ${CMAKE_COMMAND} -E create_symlink /Applications "${stage}/Applications"
  COMMAND hdiutil create -ov -volname "${app_name}" -srcfolder "${stage}" -format UDZO
          "${CMAKE_BINARY_DIR}/${app_name}.dmg"
  COMMAND ${CMAKE_COMMAND} -E rm -rf "${stage}"
  DEPENDS sq-app VERBATIM)
