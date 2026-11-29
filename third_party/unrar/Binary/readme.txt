arm64, x64 and x86 folders contain UnRAR.dll built for ARM64, x64 and x86
correspondingly.

NoCrypt subfolders contains the version of unrar.dll built without
decryption code and RARSetPassword function. It is intended for use
in applications where presence of encryption or decryption code
is not allowed because of legal restrictions.

"NoCrypt" DLL can be distinguished from usual unrar.dll by missing
RARSetPassword exported function. It sends UCM_NEEDPASSWORD notification,
but returns CRC error for encrypted files regardless of password
provided by application.

