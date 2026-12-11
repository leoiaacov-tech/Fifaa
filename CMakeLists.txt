cmake_minimum_required(VERSION 3.20)

project(
	SuperStriker98
	LANGUAGES    C ASM
	VERSION      1.0.0
	DESCRIPTION  "Futbol estilo ISS para PS1"
)

psn00bsdk_add_executable(iss_ps1 STATIC main.c)
