file(READ "${MODULE}.meta.json.in" metadata)
file(SHA256 "${MODULE}" digest)
string(JSON metadata SET "${metadata}" sha256 "\"${digest}\"")
file(WRITE "${MODULE}.meta.json" "${metadata}\n")
