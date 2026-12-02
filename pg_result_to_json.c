/* 
 * Copyright (c) John Kaiser, http://qzforms.com
 * All rights reserved.
 * 
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 
 * 1. Redistributions of source code must retain the above copyright
 * notice, this list of conditions and the following disclaimer.
 * 
 * 2. Redistributions in binary form must reproduce the above copyright
 * notice, this list of conditions and the following disclaimer in the
 * documentation and/or other materials provided with the distribution.
 * 
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
 * FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
 * COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
 * ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include "qz.h"


// Examine a postgres data field and return the appropriate
// json type.

json_value* jval(char* pg_val){
    // has_data tests for null values and empty strings.
    if ( ! has_data(pg_val)) return json_null_new();

    // convert postgresql arrays to json arrays
    if ((pg_val[0] == '{') && (pg_val[ strlen(pg_val) - 1 ] == '}')){
        // It is a postgresql array
        char** pg_ar = parse_pg_array(pg_val);
        if (pg_ar == NULL) return json_null_new();

        int item;
        int ar_len = 0;
        for (item = 0; pg_ar[item] != NULL; item++){
            ar_len++;
        }
        json_value *js_ar = json_array_new(ar_len);
        for (item = 0; pg_ar[item] != NULL; item++){
            json_value* jitem;
            if ( has_data(pg_ar[item]) ){
                jitem = json_string_new( pg_ar[item] );
            }else{
                jitem = json_null_new();
            }
            json_array_push(js_ar, jitem);
        }
        free(pg_ar);
        return js_ar;
    }

    // The most common case
    return json_string_new(pg_val);
}

// Turn a Postgresql result set into an array of
// json objects.

char* pg_result_to_json(PGresult* rs){

    json_value* json_rs = json_array_new( PQntuples(rs) );

    int row, col;

    for (row=0; row<PQntuples(rs); row++){
        json_value* json_row = json_object_new(0);

        for (col=0; col<PQnfields(rs); col++){
            json_value* json_val = jval( PQgetvalue(rs, row, col) );
            json_object_push(json_row, PQfname(rs, col), json_val);
        }
        json_array_push(json_rs, json_row);
    }

    char* buf;
    struct json_serialize_opts opts;
    opts.mode = json_serialize_mode_multiline;
    opts.opts = json_serialize_opt_CRLF;
    opts.indent_size = 4;

    buf = malloc(json_measure_ex(json_rs, opts));
    json_serialize_ex(buf, json_rs, opts);
    json_builder_free(json_rs);

    return buf;
}

#ifdef TEST_PG_RESULT_TO_JSON

PGconn* dbconnect(int argc, char** argv){

    const char* kw[] = { "user", "password", "host", "dbname", NULL };
    enum params_names  {username, password, host, database};
    char* params[5] = { NULL, NULL, NULL, NULL, NULL };
    int ch;

    while ((ch = getopt(argc, argv, "u:p:s:d:")) != -1) {

        switch (ch) {
            case 'u':
                params[username] = optarg;
                break;

            case 'p':
                params[password] = optarg;
                break;

            case 's':
                params[host] = optarg;
                break;

            case 'd':
                params[database] = optarg;
                break;
        }
    }

    if (params[username] == NULL){
        printf("-u username is required\n");
        exit(1);
    }

    if (params[password] == NULL){
        printf("-p password is required\n");
        exit(1);
    }

    if (params[host] == NULL){
        printf("-s servername is required\n");
        exit(1);
    }

    if (params[database] == NULL){
        printf("-d database is required\n" );
        exit(1);
    }
    PGconn* conn = PQconnectdbParams(kw, (const char* const *) params, 0);

    if (PQstatus(conn) == CONNECTION_OK){
        printf("login successfull\n");
    }else{
        printf("login failed\n");
        exit(2);
     }
     return conn;
}

/* has_data - because I have to check this a bunch of times */
bool has_data(char* astr){
    if (astr == NULL) return false;
    if (astr[0] == '\0') return false;
    return true;
}

// If the indicated file exists, return its contents.
// The file is assumed to have a valid query for testing.

char* get_test_query(){
    #define TEST_QUERY_FILE "test_pg_result_to_json.sql"

    char* buf = NULL;

    struct stat sb;
    if (stat(TEST_QUERY_FILE, &sb) == 0){
        int fd = open(TEST_QUERY_FILE, O_RDONLY);
        if (fd > 0){
            buf = calloc(sb.st_size+2, 1);
            read(fd, buf, sb.st_size);
            printf("test query\n%s\n", buf);
        }
    }
    return buf;
}

int main(int argc, char** argv){

    PGconn* conn = dbconnect(argc, argv);

    char* query = get_test_query();
    if (query == NULL){
        // Test query not specified, use a generic default test query.
        query =
        "SELECT form_name, handler_name, schema_name, table_name "
        "FROM qz.form "
        "WHERE schema_name = 'qz' "
        "ORDER BY form_name, handler_name";
    }
    PGresult* rs = PQexec(conn, query);
    printf("query result: %s tuples: %d fields: %d\n",
        PQresStatus( PQresultStatus(rs) ),
        PQntuples(rs),
        PQnfields(rs));

    double start_time = gettime();
    char* json_buf = pg_result_to_json(rs);
    double end_time = gettime();
    printf("%s\n", json_buf);
    printf("time to convert pg data to json %f\n",
        end_time - start_time);

    free(json_buf);
    return 0;
}
#endif
