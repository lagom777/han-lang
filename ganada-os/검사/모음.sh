#!/bin/sh
# 모음 검사 — 한 파일에 모은 작은 프로그램마다, 나온 글이 적어 둔 것과 같고 종료값이 1 인지 본다.
#   sh 검사/모음.sh 묶기 검사/묶기오류.모음     묶다가 나는 오류
#   sh 검사/모음.sh 실행 검사/실행오류.모음     돌리다가 나는 오류
#
# 모음 파일:  === 이름 / 원문 / --- / 나와야 할 글
kind=$1
file=$2
dir=산출/모음-$kind
rm -rf "$dir"
mkdir -p "$dir"
awk -v d="$dir" '
/^=== / { if (f) close(f); n++; f = d "/" n ".이름"; print substr($0, 5) > f; close(f)
          f = d "/" n ".ㄱㄴㄷ"; printf "" > f; next }
/^---$/ { close(f); f = d "/" n ".기대"; printf "" > f; next }
        { print > f }
' "$file"

n=0
bad=0
while [ -f "$dir/$((n + 1)).이름" ]; do
	n=$((n + 1))
	b=$dir/$n
	if [ "$kind" = 묶기 ]; then
		timeout 10 ./산출/첫묶기 "$b.ㄱㄴㄷ" "$b.ㄱㅂ" >"$b.결과" 2>&1
		c=$?
	else
		./산출/첫묶기 "$b.ㄱㄴㄷ" "$b.ㄱㅂ" >"$b.결과" 2>&1 && ./낳기 "$b.ㄱㅂ" "$b.실행" >"$b.결과" 2>&1 &&
			chmod +x "$b.실행" && timeout 10 "$b.실행" >"$b.결과" 2>&1 </dev/null
		c=$?
	fi
	if [ $c -ne 1 ] || ! cmp -s "$b.기대" "$b.결과"; then
		bad=$((bad + 1))
		echo "=== $(cat "$b.이름") === 종료 $c"
		diff -u "$b.기대" "$b.결과"
	fi
done
if [ $n -eq 0 ] || [ $bad -ne 0 ]; then
	echo "$kind 오류 검사: $n건 가운데 $bad건이 다르다"
	exit 1
fi
echo "$kind 오류 $n건 통과"
