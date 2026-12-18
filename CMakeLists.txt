cmake_minimum_required(VERSION 3.16)

set(_vacuum_os2_cross_compile_default OFF)
if (DEFINED ENV{OS2EMX_PREFIX} AND NOT "$ENV{OS2EMX_PREFIX}" STREQUAL "")
	set(_vacuum_os2_cross_compile_default ON)
endif()
option(VACUUM_OS2_CROSS_COMPILE
	"Cross-compile Vacuum and its plugins for OS/2 using the Qt6 OS/2 toolchain"
	${_vacuum_os2_cross_compile_default})
set(VACUUM_OS2_TOOLCHAIN_FILE ""
	CACHE FILEPATH "CMake toolchain file used by VACUUM_OS2_CROSS_COMPILE")
if (VACUUM_OS2_CROSS_COMPILE AND NOT CMAKE_TOOLCHAIN_FILE)
	if ("${VACUUM_OS2_TOOLCHAIN_FILE}" STREQUAL "")
		foreach(_vacuum_toolchain_candidate
				"$ENV{CMAKE_TOOLCHAIN_FILE}"
				"$ENV{OS2EMX_CMAKE_TOOLCHAIN_FILE}"
				"${CMAKE_SOURCE_DIR}/../crosscompiling/qt6-base-os2/cmake/qt6-os2.cmake")
			if (NOT "${_vacuum_toolchain_candidate}" STREQUAL "" AND
				EXISTS "${_vacuum_toolchain_candidate}")
				set(VACUUM_OS2_TOOLCHAIN_FILE "${_vacuum_toolchain_candidate}"
					CACHE FILEPATH "CMake toolchain file used by VACUUM_OS2_CROSS_COMPILE")
				break()
			endif()
		endforeach()
	endif()
	if ("${VACUUM_OS2_TOOLCHAIN_FILE}" STREQUAL "")
		message(FATAL_ERROR
			"VACUUM_OS2_CROSS_COMPILE requires CMAKE_TOOLCHAIN_FILE or "
			"VACUUM_OS2_TOOLCHAIN_FILE. Enter the OS/2 shell or set the toolchain path.")
	endif()
	set(CMAKE_TOOLCHAIN_FILE "${VACUUM_OS2_TOOLCHAIN_FILE}"
		CACHE FILEPATH "CMake toolchain file" FORCE)
endif()

if (VACUUM_OS2_CROSS_COMPILE AND NOT OS2EMX_PREFIX AND
	DEFINED ENV{OS2EMX_PREFIX})
	set(OS2EMX_PREFIX "$ENV{OS2EMX_PREFIX}" CACHE PATH
		"OS/2 cross-compilation prefix")
endif()

if (VACUUM_OS2_CROSS_COMPILE AND NOT CMAKE_BUILD_TYPE)
	# The installed OS/2 Qt packages provide Release imported configurations.
	set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(VERSION "2.2.0")
project(vacuum-chat VERSION "${VERSION}" LANGUAGES C CXX)
add_compile_definitions(CLIENT_VERSION=\"${PROJECT_VERSION}\")

set(VACUUM_PYTHON_EXECUTABLE "python3" CACHE STRING "Python interpreter used by the check target")
set(VACUUM_GIT_EXECUTABLE "git" CACHE STRING "Git executable used by the check target")

if (OS2)
	list(PREPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
	list(APPEND CMAKE_MODULE_PATH "${CMAKE_PREFIX_PATH}/lib/cmake/Qt6")
	# The OS/2 Qt build currently does not install every static plugin target
	# referenced by its generated Qt6*Plugins.cmake files.  Do not make the
	# application configuration depend on those incomplete auto-import lists.
	set(QT_SKIP_AUTO_PLUGIN_INCLUSION ON)
	set(QT_SKIP_AUTO_QML_PLUGIN_INCLUSION ON)
	# The OS/2 CMake port aborts inside its built-in include_directories()
	# command. Preserve the project-wide include roots through compiler flags;
	# source-file-local quoted includes remain handled by the compiler.
	function(include_directories)
	endfunction()
	set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -idirafter D:/usr/include -I${CMAKE_SOURCE_DIR}/src -I${CMAKE_SOURCE_DIR}/src/thirdparty/zlib -I${CMAKE_SOURCE_DIR}/src/thirdparty/idn")
	set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -idirafter D:/usr/include -I${CMAKE_SOURCE_DIR}/src -I${CMAKE_SOURCE_DIR}/src/thirdparty/zlib -I${CMAKE_SOURCE_DIR}/src/thirdparty/idn")
	list(APPEND CMAKE_AUTOMOC_MOC_OPTIONS "-I${CMAKE_SOURCE_DIR}/src")
	set(CMAKE_CXX_CREATE_SHARED_LIBRARY
		"<CMAKE_CXX_COMPILER> <LANGUAGE_COMPILE_FLAGS> <CMAKE_SHARED_LIBRARY_CXX_FLAGS> <LINK_FLAGS> <CMAKE_SHARED_LIBRARY_CREATE_CXX_FLAGS> -o <TARGET> <OBJECTS> <LINK_LIBRARIES> <TARGET_BASE>.def")
endif (OS2)

if (OS2)
	# The OS/2 Qt package exports a dependency on Threads::Threads, but its
	# threads are provided by the OS/2 platform rather than pthreads_s.a. Avoid
	# FindThreads: its static try-compile can falsely detect -lpthreads here.
	add_library(Threads::Threads INTERFACE IMPORTED GLOBAL)
else()
	find_package(Threads REQUIRED)
endif()

if (VACUUM_OS2_CROSS_COMPILE AND OS2EMX_PREFIX)
	set(_vacuum_qt_target_prefix "${OS2EMX_PREFIX}")
	if (NOT QT_HOST_PATH)
		if (DEFINED ENV{QT_HOST_PATH} AND NOT "$ENV{QT_HOST_PATH}" STREQUAL "")
			set(QT_HOST_PATH "$ENV{QT_HOST_PATH}")
		else()
			# The OS/2 Nix prefix also contains the native Qt host-tool packages.
			set(QT_HOST_PATH "${_vacuum_qt_target_prefix}")
		endif()
	endif()
	if (NOT QT_HOST_PATH_CMAKE_DIR)
		set(QT_HOST_PATH_CMAKE_DIR "${QT_HOST_PATH}/lib/cmake" CACHE PATH
			"Directory containing host Qt CMake packages")
	endif()
	if (NOT Qt6_DIR OR "${Qt6_DIR}" MATCHES "-NOTFOUND$")
		set(Qt6_DIR "${_vacuum_qt_target_prefix}/lib/cmake/Qt6" CACHE PATH
			"OS/2 Qt6 package directory" FORCE)
	endif()
	if (NOT CMAKE_PREFIX_PATH)
		set(CMAKE_PREFIX_PATH "${_vacuum_qt_target_prefix}" CACHE STRING
			"Search prefix for OS/2 Qt packages")
	elseif (NOT "${_vacuum_qt_target_prefix}" IN_LIST CMAKE_PREFIX_PATH)
		list(PREPEND CMAKE_PREFIX_PATH "${_vacuum_qt_target_prefix}")
		set(CMAKE_PREFIX_PATH "${CMAKE_PREFIX_PATH}" CACHE STRING
			"Search prefix for OS/2 Qt packages" FORCE)
	endif()
	foreach(_vacuum_qt_component Core Gui Widgets Network Xml Sql SerialPort)
		set(_vacuum_qt_component_dir
			"${_vacuum_qt_target_prefix}/lib/cmake/Qt6${_vacuum_qt_component}")
		if (EXISTS "${_vacuum_qt_component_dir}/Qt6${_vacuum_qt_component}Config.cmake" AND
			NOT Qt6${_vacuum_qt_component}_DIR)
			set(Qt6${_vacuum_qt_component}_DIR "${_vacuum_qt_component_dir}"
				CACHE PATH "OS/2 Qt6${_vacuum_qt_component} package directory")
		endif()
	endforeach()
	foreach(_vacuum_qt_tool_component Core Gui Widgets)
		set(_vacuum_qt_tool_dir
			"${QT_HOST_PATH}/lib/cmake/Qt6${_vacuum_qt_tool_component}Tools")
		if (EXISTS "${_vacuum_qt_tool_dir}/Qt6${_vacuum_qt_tool_component}ToolsConfig.cmake" AND
			NOT Qt6${_vacuum_qt_tool_component}Tools_DIR)
			set(Qt6${_vacuum_qt_tool_component}Tools_DIR "${_vacuum_qt_tool_dir}"
				CACHE PATH "Host Qt6${_vacuum_qt_tool_component}Tools package directory")
		endif()
	endforeach()
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network Xml Sql)

if (OS2)
	get_filename_component(_vacuum_qt_cmake_dir "${Qt6Core_DIR}" DIRECTORY)
	get_filename_component(_vacuum_qt_lib_dir "${_vacuum_qt_cmake_dir}" DIRECTORY)
	get_filename_component(_vacuum_qt_prefix "${_vacuum_qt_lib_dir}" DIRECTORY)
	foreach(_vacuum_qt_component Core Gui Widgets Network Xml Sql)
		set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -I${_vacuum_qt_prefix}/include/Qt${_vacuum_qt_component}")
		list(APPEND CMAKE_AUTOMOC_MOC_OPTIONS
			"-I${_vacuum_qt_prefix}/include/Qt${_vacuum_qt_component}")
	endforeach()
endif()

set(VACUUM_OS2_QT_STATIC_LIB_DIR ""
	CACHE PATH "Directory containing the static OS/2 Qt6 archives")
if (OS2 AND NOT "${VACUUM_OS2_QT_STATIC_LIB_DIR}" STREQUAL "")
	foreach(_vacuum_qt_component Core Gui Widgets Network Xml Sql)
		set(_vacuum_qt_archive
			"${VACUUM_OS2_QT_STATIC_LIB_DIR}/Qt6${_vacuum_qt_component}.a")
		if (NOT EXISTS "${_vacuum_qt_archive}")
			message(FATAL_ERROR "Missing OS/2 static Qt archive: ${_vacuum_qt_archive}")
		endif()
		# The existing Qt OS/2 package describes these static archives as
		# imported shared-library implementations. Override only the imported
		# archive path so every Vacuum target uses the working .a files.
		set_target_properties(Qt6::${_vacuum_qt_component} PROPERTIES
			IMPORTED_IMPLIB "${_vacuum_qt_archive}"
			IMPORTED_IMPLIB_DEBUG "${_vacuum_qt_archive}"
			IMPORTED_IMPLIB_RELEASE "${_vacuum_qt_archive}")
	endforeach()
endif()

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

add_custom_target(updatets)

include("src/make/config.cmake")
include("src/translations/languages.cmake")
include_directories(BEFORE "${CMAKE_BINARY_DIR}/src")
include_directories("${CMAKE_SOURCE_DIR}/src")

if (OS2)
	# Static OpenSSL on OS/2 links libcrypto.a, which references pthread
	# functions through an OMF import library living next to that archive.
	# FindOpenSSL does not know about it, so attach it once to the imported
	# target.  Every consumer of OpenSSL::Crypto then gets the required link
	# order (crypto archive first, pthread import after it); without this the
	# OS/2 linker reports E2028 for every _pthread_* symbol.
	find_package(OpenSSL QUIET)
	if (OpenSSL_FOUND)
		get_filename_component(_vacuum_openssl_lib_dir
			"${OPENSSL_CRYPTO_LIBRARY}" DIRECTORY)
		set(_vacuum_os2_pthread_implib "${_vacuum_openssl_lib_dir}/pthreads_s.a")
		if (NOT EXISTS "${_vacuum_os2_pthread_implib}")
			message(FATAL_ERROR
				"Missing OS/2 pthread OMF import library: ${_vacuum_os2_pthread_implib}")
		endif()
		set_property(TARGET OpenSSL::Crypto APPEND PROPERTY
			INTERFACE_LINK_LIBRARIES "${_vacuum_os2_pthread_implib}")

		# Ship the runtime DLLs needed by static OpenSSL and its pthread
		# import independently of which plugins are enabled.
		foreach(_vacuum_openssl_runtime_dll crypto3.dll ssl3.dll pthr01.dll)
			set(_vacuum_openssl_runtime_dll_path
				"${_vacuum_openssl_lib_dir}/${_vacuum_openssl_runtime_dll}")
			if (EXISTS "${_vacuum_openssl_runtime_dll_path}")
				install(FILES "${_vacuum_openssl_runtime_dll_path}"
					DESTINATION "${INSTALL_BINS}")
			endif()
		endforeach()
	endif()

	# Qt and the kLIBC/GCC runtime stay dynamic even though the link uses
	# import libraries.  Include them (plus the Qt plugins) so an installed
	# Vacuum does not depend on a separately installed toolchain.
	foreach(_vacuum_qt_dll IN ITEMS
			Qt6Core.dll Qt6Gui.dll Qt6Wgt.dll Qt6Net.dll Qt6Xml.dll Qt6Sql.dll Qt6SP.dll)
		set(_vacuum_qt_dll_path "${_vacuum_qt_prefix}/lib/${_vacuum_qt_dll}")
		if (EXISTS "${_vacuum_qt_dll_path}")
			install(FILES "${_vacuum_qt_dll_path}" DESTINATION "${INSTALL_BINS}")
		endif()
	endforeach()
	foreach(_vacuum_qt_plugin_dir IN ITEMS platforms imageformats sqldrivers tls)
		set(_vacuum_qt_plugin_src "${_vacuum_qt_prefix}/plugins/${_vacuum_qt_plugin_dir}")
		if (IS_DIRECTORY "${_vacuum_qt_plugin_src}")
			install(DIRECTORY "${_vacuum_qt_plugin_src}/"
				DESTINATION "${INSTALL_BINS}/plugins/${_vacuum_qt_plugin_dir}"
				FILES_MATCHING PATTERN "*.dll")
		endif()
	endforeach()
	foreach(_vacuum_runtime_dll IN ITEMS
			"${CMAKE_SYSROOT}/lib/gcc1.dll"
			"${CMAKE_SYSROOT}/lib/stdc++6.dll"
			"${CMAKE_SYSROOT}/lib/ssp0.dll"
			"${CMAKE_SYSROOT}/lib/libcn0.dll"
			"${CMAKE_SYSROOT}/lib/libcx0.dll"
			"${_vacuum_qt_prefix}/lib/libcx0.dll"
			"${_vacuum_qt_prefix}/lib/olm.dll")
		if (EXISTS "${_vacuum_runtime_dll}")
			install(FILES "${_vacuum_runtime_dll}" DESTINATION "${INSTALL_BINS}")
		endif()
	endforeach()

	# QSQLITE on OS/2 imports sqlite30.dll. Without it the Matrix database
	# (including E2EE keys) cannot be opened, so make it a hard requirement.
	set(VACUUM_OS2_SQLITE30_DLL
		"${CMAKE_SOURCE_DIR}/src/packages/os2/sqlite30.dll"
		CACHE FILEPATH "OS/2 SQLite runtime DLL required by the Qt SQL driver")
	if (NOT EXISTS "${VACUUM_OS2_SQLITE30_DLL}")
		message(FATAL_ERROR
			"Missing required OS/2 SQLite runtime DLL: ${VACUUM_OS2_SQLITE30_DLL}. "
			"Place sqlite30.dll in src/packages/os2/ or set VACUUM_OS2_SQLITE30_DLL.")
	endif()
endif (OS2)

install(DIRECTORY "resources/menuicons"
	DESTINATION "${INSTALL_RESOURCES}"
	PATTERN ".svn" EXCLUDE)

include("src/packages/package.cmake")

set(INSTALL_SDK YES CACHE BOOL "Install files needed to build custom plugins")
set(INSTALL_DOCS YES CACHE BOOL "Install documentation (currently it's only AUTHORS, CHANGELOG.md, README.md and COPYING)")
set(LANGS "" CACHE STRING "List of languages to build localization for (this variable overrides any of LANG_*)")
set(USED_LANGS "" CACHE INTERNAL "List of languages actually used for generating targets")
add_lang_options()

set(FORCE_BUNDLED_MINIZIP NO CACHE BOOL "Use bundled minizip even if local system have one")

find_library(SYSTEM_ZLIB_FOUND z)
find_library(SYSTEM_IDN_FOUND idn)
find_library(SYSTEM_MINIZIP_FOUND minizip)
find_library(SYSTEM_QTLOCKEDFILE_FOUND QtSolutions_LockedFile-2.4)

if (FORCE_BUNDLED_MINIZIP)
	set(SYSTEM_MINIZIP_FOUND NO)
endif (FORCE_BUNDLED_MINIZIP)

if (SYSTEM_ZLIB_FOUND)
	add_definitions(-DUSE_SYSTEM_ZLIB)
endif (SYSTEM_ZLIB_FOUND)

if (SYSTEM_IDN_FOUND)
	add_definitions(-DUSE_SYSTEM_IDN)
endif (SYSTEM_IDN_FOUND)

if (SYSTEM_MINIZIP_FOUND)
	add_definitions(-DUSE_SYSTEM_MINIZIP)
endif (SYSTEM_MINIZIP_FOUND)

if (SYSTEM_QTLOCKEDFILE_FOUND)
	add_definitions(-DUSE_SYSTEM_QTLOCKEDFILE)
endif (SYSTEM_QTLOCKEDFILE_FOUND)

if ("${LANGS}" STREQUAL "")
	process_lang_options()
else ("${LANGS}" STREQUAL "")
	set_enabled_langs("${LANGS}")
endif ("${LANGS}" STREQUAL "")

if (INSTALL_DOCS)
	install(FILES "AUTHORS" "CHANGELOG.md" "README.md" "COPYING" "TRANSLATORS"
		DESTINATION "${INSTALL_DOCUMENTS}")
endif (INSTALL_DOCS)

add_subdirectory(src)

add_custom_target(check
	COMMAND "${VACUUM_PYTHON_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/matrix_protocol_smoke.py"
	COMMAND "${VACUUM_GIT_EXECUTABLE}" -c core.whitespace=cr-at-eol diff --check
	WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
	COMMENT "Running source and smoke checks"
	VERBATIM)
add_dependencies(check chatmessagehandler recentcontacts)

# runtime deps on Windows
if (WIN32)
	set(WEBKIT_WITHOUT_PHONON NO CACHE BOOL "Turn this flag ON if you use QtWebKit built without Phonon support")
	set(WEBKIT_WITHOUT_XMLPATTERNS NO CACHE BOOL "Turn this flag ON if you use QtWebKit built without QtXmlPatterns")
	cpack_add_component_group(libs
		DISPLAY_NAME "Shared libraries"
		DESCRIPTION "Required libraries that already may be present in your system")
	set(QT_LIBS "${QT_LIBRARY_DIR}/../bin/Qt6Core.dll"
		"${QT_LIBRARY_DIR}/../bin/Qt6Gui.dll"
		"${QT_LIBRARY_DIR}/../bin/Qt6Network.dll"
		"${QT_LIBRARY_DIR}/../bin/Qt6Xml.dll"
		"${QT_LIBRARY_DIR}/../bin/Qt6Widgets.dll")
	install(FILES ${QT_LIBS}
		DESTINATION "."
		COMPONENT qt_libs)
	install(DIRECTORY "${QT_PLUGINS_DIR}/imageformats"
		DESTINATION "."
		COMPONENT qt_libs
		FILES_MATCHING
		PATTERN "*.dll"
		PATTERN "*d4.dll" EXCLUDE)
	cpack_add_component(qt_libs
		DISPLAY_NAME "Qt6 libraries"
		DESCRIPTION "May be unchecked if you already have working Qt6 installation"
		GROUP libs)
	# Qt localization
	foreach(LANG ${LOCALIZED_LANGS})
		string(SUBSTRING ${LANG} 0 2 SHORTLANG)
		install(FILES "${QT_TRANSLATIONS_DIR}/qt_${SHORTLANG}.qm"
			DESTINATION "${INSTALL_TRANSLATIONS}/${LANG}"
			COMPONENT qt_${LANG})
		cpack_add_component(qt_${LANG}
			DISPLAY_NAME "Qt6 translation"
			GROUP ${LANG}_translation
			DEPENDS qt_libs)
	endforeach(LANG)

	install(FILES "libeay32.dll" "ssleay32.dll"
		DESTINATION "."
		COMPONENT openssl_libs)
	cpack_add_component(openssl_libs
		DISPLAY_NAME "OpenSSL libraries"
		DESCRIPTION "May be unchecked if you already have OpenSSL installed"
		GROUP libs)

	if (MINGW)
		install(FILES "mingwm10.dll" "libgcc_s_dw2-1.dll"
			DESTINATION "."
			COMPONENT mingw_runtime)
		cpack_add_component(mingw_runtime
			DISPLAY_NAME "MinGW runtime libraries"
			DESCRIPTION "May be unchecked if you already have MinGW installed"
			GROUP libs)
	elseif (MSVC)
		# TODO: check these patterns
		file(GLOB MSVC_DLLS "msvc*.dll")
		file(GLOB MANIFEST "Microsoft.VC*.CRT.manifest")
		install(FILES ${MSVC_DLLS} ${MANIFEST}
			DESTINATION "."
			COMPONENT msvc_runtime)
		cpack_add_component(msvc_runtime
			DISPLAY_NAME "MSVC runtime libraries"
			DESCRIPTION "May be unchecked if you already have MS Visual C++ or it's redistributable package installed"
			GROUP libs)
	endif (MINGW)
endif (WIN32)

if (INSTALL_SDK)
	cpack_add_component(sdk
		DISPLAY_NAME "SDK"
		DESCRIPTION "Files needed to build custom plugins"
		DISABLED)
endif (INSTALL_SDK)
