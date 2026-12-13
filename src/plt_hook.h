#pragma once
// 把 lib 里所有指向 sym 的 GOT 条目替换成 repl，返回命中数量；first_orig 取第一个原值
int patch_got(const char* lib, const char* sym, void* repl, void** first_orig);
