/* #line with a file name (3.0.1 renames the current file: COS_FileMakeSpec) */
const char* file0 = __FILE__;
int line0 = __LINE__;

#line 10
int line10 = __LINE__;

#line 1 "g_data.c"
const char* file1 = __FILE__;
int line1 = __LINE__;

#line 100 "sub/dir/other.c"
const char* file2 = __FILE__;
int line2 = __LINE__;

#line 200 "../up.c"
const char* file3 = __FILE__;
int line3 = __LINE__;

#line 300 "trailing."
const char* file4 = __FILE__;
int line4 = __LINE__;

int f(int x) {
#line 400 "inside.c"
    return x + __LINE__;
}
