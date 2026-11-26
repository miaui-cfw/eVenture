# Writes DIR/index.json: the .cyoa books in DIR, sorted (the reader page's "Play an example…").
#   cmake -DDIR=site/books -P book_index.cmake
file(GLOB books RELATIVE "${DIR}" "${DIR}/*.cyoa")
list(SORT books)
set(json "[")
set(sep "")
foreach(b IN LISTS books)
    string(REPLACE "\\" "\\\\" b "${b}")
    string(REPLACE "\"" "\\\"" b "${b}")
    string(APPEND json "${sep}\"${b}\"")
    set(sep ", ")
endforeach()
file(WRITE "${DIR}/index.json" "${json}]\n")
