# CMake generated Testfile for 
# Source directory: D:/Develop/ETS2Coach_BJ_announce
# Build directory: D:/Develop/ETS2Coach_BJ_announce/build
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test("sdk_callback_simulation" "C:/Program Files/Python39/python.exe" "D:/Develop/ETS2Coach_BJ_announce/tests/verify.py" "D:/Develop/ETS2Coach_BJ_announce/build/sdk_host.exe" "D:/Develop/ETS2Coach_BJ_announce/build/CoachAnnouncer.dll")
set_tests_properties("sdk_callback_simulation" PROPERTIES  _BACKTRACE_TRIPLES "D:/Develop/ETS2Coach_BJ_announce/CMakeLists.txt;77;add_test;D:/Develop/ETS2Coach_BJ_announce/CMakeLists.txt;0;")
add_test("announcement_route" "D:/Develop/ETS2Coach_BJ_announce/build/route_host.exe")
set_tests_properties("announcement_route" PROPERTIES  _BACKTRACE_TRIPLES "D:/Develop/ETS2Coach_BJ_announce/CMakeLists.txt;90;add_test;D:/Develop/ETS2Coach_BJ_announce/CMakeLists.txt;0;")
add_test("announcement_audio" "C:/Program Files/Python39/python.exe" "D:/Develop/ETS2Coach_BJ_announce/tests/audio_fixture.py" "D:/Develop/ETS2Coach_BJ_announce/build/audio_host.exe" "D:/Develop/ETS2Coach_BJ_announce/02-LocalAppData/CoachAnnouncer/audio")
set_tests_properties("announcement_audio" PROPERTIES  _BACKTRACE_TRIPLES "D:/Develop/ETS2Coach_BJ_announce/CMakeLists.txt;98;add_test;D:/Develop/ETS2Coach_BJ_announce/CMakeLists.txt;0;")
add_test("vehicle_doors_matching" "D:/Develop/ETS2Coach_BJ_announce/build/vehicle_doors_host.exe")
set_tests_properties("vehicle_doors_matching" PROPERTIES  _BACKTRACE_TRIPLES "D:/Develop/ETS2Coach_BJ_announce/CMakeLists.txt;110;add_test;D:/Develop/ETS2Coach_BJ_announce/CMakeLists.txt;0;")
add_test("automatic_trigger" "C:/Program Files/Python39/python.exe" "-c" "import subprocess, sys, tempfile; d = tempfile.TemporaryDirectory(); sys.exit(subprocess.call([sys.argv[1], d.name]))" "D:/Develop/ETS2Coach_BJ_announce/build/automatic_host.exe")
set_tests_properties("automatic_trigger" PROPERTIES  _BACKTRACE_TRIPLES "D:/Develop/ETS2Coach_BJ_announce/CMakeLists.txt;118;add_test;D:/Develop/ETS2Coach_BJ_announce/CMakeLists.txt;0;")
