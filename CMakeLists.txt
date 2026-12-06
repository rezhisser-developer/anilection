cmake_minimum_required(VERSION 3.19)
project(anilection LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network)

qt_standard_project_setup()

if(WIN32)
    set(APP_ICON_RESOURCE ${CMAKE_CURRENT_SOURCE_DIR}/icon/anilection.rc)
endif()

qt_add_executable(anilection
    WIN32 MACOSX_BUNDLE
    ${APP_ICON_RESOURCE}
    main.cpp
    mainwindow.cpp
    mainwindow.h
    mainwindow_storage.cpp
    mainwindow_sync.cpp
    mainwindow_transfer.cpp
    mainwindow_filter.cpp
    mainwindow_merge.cpp
    collectionstore.h   collectionstore.cpp
    collectionio.h      collectionio.cpp

    addanimedialog.h   addanimedialog.cpp
    animedetailsdialog.h animedetailsdialog.cpp
    scorespinbox.h
    filterpanel.h      filterpanel.cpp
    filterstate.h      filterstate.cpp
    wheeldragscroll.h  wheeldragscroll.cpp
    flowlayout.h       flowlayout.cpp
    animecardwidget.h  animecardwidget.cpp
    categorywidget.h   categorywidget.cpp
    animelistview.h    animelistview.cpp
    multidrag.h        multidrag.cpp
    postereditor.h     postereditor.cpp
    syncstatuspopup.h  syncstatuspopup.cpp
    statsspinner.h  statsspinner.cpp
    foldercardwidget.h foldercardwidget.cpp
    listdropbutton.h   listdropbutton.cpp
    shikimoriauth.h    shikimoriauth.cpp
    shikimorirates.h   shikimorirates.cpp
    shikimoriinfo.h    shikimoriinfo.cpp
    secrets.h
    .gitignore
    theme.h theme.cpp
    inputdialog.h inputdialog.cpp
    animations.h animations.cpp
    settingsdialog.h settingsdialog.cpp


)

target_link_libraries(anilection
    PRIVATE
    Qt6::Widgets
    Qt6::Network
)

install(TARGETS anilection
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

qt_generate_deploy_app_script(
    TARGET anilection
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})

# Иконка для окна и диалогов (встраивается в exe)
qt_add_resources(anilection "app_icons"
    PREFIX "/"
    BASE ${CMAKE_CURRENT_SOURCE_DIR}/icon
    FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/icon/anilection_512.png
)
