# Code from outside the repository, pinned: each archive by its SHA-256. tools/fetch.py downloads them on the host into
# PT_SOURCES (the build has no network), and pt_unpack checks them again before use. One line each, as fetch.py reads:
#   pt_source(NAME FILE URL SHA256)

# Lua 5.4.9: the hash is the one lua.org publishes beside the file.
pt_source(lua lua-5.4.9.tar.gz https://www.lua.org/ftp/lua-5.4.9.tar.gz 2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6)
# LuaJIT has no releases: commit b82d612 of its v2.1 branch, as GitHub archives it. The hash is the one recorded when
# it was first downloaded, two downloads agreeing; the commit id pins the content as well.
pt_source(luajit luajit-b82d612fe6d4d9901e63cb9fb9d7ddd201b03180.tar.gz https://github.com/LuaJIT/LuaJIT/archive/b82d612fe6d4d9901e63cb9fb9d7ddd201b03180.tar.gz f3d3ac2702e8fac5e7db30d8ac8092e5180113f769d6f5ae0ac88d1f79c2ae9e)
