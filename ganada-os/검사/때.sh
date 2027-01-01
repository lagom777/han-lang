#!/bin/sh
# 시간대 검사 — 오늘() 지금() 을 리눅스의 date 와 견준다. 지금 시각은 정해 둘 수 없으므로, 앞뒤로 date 를
# 불러 그 사이에 들어오는지 본다. 같은 꼴의 글이라 글로 견주면 앞선 것이 작다.
#   sh 검사/때.sh        (ganada-os 폴더에서. make 검사 가 부른다)
set -e
dir=산출/때
rm -rf "$dir"
mkdir -p "$dir"
printf '날 = 오늘()\n출력(날 + " " + 지금())\n' > "$dir/a.ㄱㄴㄷ"
./산출/첫묶기 "$dir/a.ㄱㄴㄷ" "$dir/a.ㄱㅂ"
./낳기 "$dir/a.ㄱㅂ" "$dir/a"
chmod +x "$dir/a"

n=0
bad=0
# 시간대 이름, 파일 길, 파일 없이 적은 규칙, 없는 이름(세계 표준시)
for tz in UTC0 Asia/Seoul :Asia/Seoul /usr/share/zoneinfo/Asia/Kolkata America/New_York Europe/London \
	Australia/Lord_Howe Pacific/Chatham America/St_Johns KST-9 '<+0545>-5:45' \
	'EST5EDT,M3.2.0,M11.1.0' 'NZST-12NZDT,M9.5.0,M4.1.0/3' '' No/Such_Zone; do
	n=$((n + 1))
	before=$(TZ="$tz" date '+%F %T')
	got=$(TZ="$tz" "$dir/a")
	after=$(TZ="$tz" date '+%F %T')
	if ! awk -v a="$before" -v g="$got" -v b="$after" 'BEGIN { exit !(a "" <= g "" && g "" <= b "") }'; then
		echo "시간대 '$tz': date 는 $before ~ $after, 가나다는 $got"
		bad=$((bad + 1))
	fi
done

# TZ 를 안 주면 /etc/localtime 을 읽는다
n=$((n + 1))
before=$(env -u TZ date '+%F %T')
got=$(env -u TZ "$dir/a")
after=$(env -u TZ date '+%F %T')
if ! awk -v a="$before" -v g="$got" -v b="$after" 'BEGIN { exit !(a "" <= g "" && g "" <= b "") }'; then
	echo "TZ 없이: date 는 $before ~ $after, 가나다는 $got"
	bad=$((bad + 1))
fi

# TZ 와 이름이 비슷한 환경은 본체만체한다
n=$((n + 1))
before=$(env -u TZ date '+%F %T')
got=$(env -u TZ TA=Pacific/Chatham TZX=Pacific/Chatham aZ=Pacific/Chatham "$dir/a")
after=$(env -u TZ date '+%F %T')
if ! awk -v a="$before" -v g="$got" -v b="$after" 'BEGIN { exit !(a "" <= g "" && g "" <= b "") }'; then
	echo "TZ 비슷한 이름: date 는 $before ~ $after, 가나다는 $got"
	bad=$((bad + 1))
fi

# TZ 로 시작하는 다른 이름(TZDIR 따위)을 TZ 로 알아듣지 않는다
n=$((n + 1))
got=$(env -i TZDIR=/usr/share/zoneinfo TZQ=x TZ=KST-9 "$dir/a") || got="멈췄다"
before=$(TZ=KST-9 date '+%F %H')
case $got in
"$before"*) ;;
*)
	# 그 사이에 시가 바뀌었을 수 있다
	case $got in "$(TZ=KST-9 date '+%F %H')"*) ;; *) echo "TZDIR·TZQ 뒤의 TZ: date 는 $before 시, 가나다는 $got"; bad=$((bad + 1)) ;; esac
	;;
esac

# 흐른초() 는 초를 센다. 1.3 이 될 때까지 도는 프로그램은 실제로도 1초는 걸려야 하고, 값은 뒤로 가지 않는다
n=$((n + 1))
printf '앞 = 흐른초()\n뒤로 = 0\n동안 앞 < 1.3 {\n이번 = 흐른초()\n만약 이번 < 앞 { 뒤로 += 1 }\n앞 = 이번\n}\n출력(뒤로)\n' > "$dir/c.ㄱㄴㄷ"
./산출/첫묶기 "$dir/c.ㄱㄴㄷ" "$dir/c.ㄱㅂ"
./낳기 "$dir/c.ㄱㅂ" "$dir/c"
chmod +x "$dir/c"
before=$(date +%s%N)
got=$(timeout 20 "$dir/c") || got="끝나지 않는다"
after=$(date +%s%N)
spent=$(((after - before) / 1000000))
if [ "$got" != 0 ] || [ $spent -lt 1300 ] || [ $spent -gt 6000 ]; then
	echo "흐른초: 뒤로 간 수 $got, 걸린 시간 ${spent}밀리초"
	bad=$((bad + 1))
fi

# 시계를 정해 넣는 검사. 언제 돌려도 여름 시간의 앞뒤, 해의 끝, 옛날을 똑같이 살핀다.
# 시계를 셋째 파일에서 받는 낳기를 따로 만든다. 한 줄은 "TZ|1970년부터의 초|나와야 할 글"
mkdir -p "$dir/산출"
ln -s "$(pwd)/시드" "$dir/시드"
(cd "$dir" && as --64 --defsym 가짜시계=1 -o 산출/뼈.o 시드/뼈.s &&
	ld -Ttext=0x400078 --oformat=binary -e _start -o 산출/뼈.bin 산출/뼈.o &&
	as --64 -o 산출/낳기.o 시드/낳기.s && ld -o 낳기 산출/낳기.o)
"$dir/낳기" "$dir/a.ㄱㅂ" "$dir/b"
chmod +x "$dir/b"

# 수 하나를 여덟 바이트로
bytes8() {
	v=$1
	i=0
	while [ $i -lt 8 ]; do
		printf "\\$(printf '%o' $((v & 255)))"
		v=$((v >> 8))
		i=$((i + 1))
	done
}

# fixed TZ 초 나와야할글 어느것
fixed() {
	n=$((n + 1))
	{ bytes8 "$2"; bytes8 "$2"; } > "$dir/clock"
	got=$(TZ="$1" "$dir/b" 3< "$dir/clock") || got="멈췄다($got)"
	if [ "$got" != "$3" ]; then
		echo "시간대 '$4', 초 $2: 나와야 할 것은 $3, 가나다는 $got"
		bad=$((bad + 1))
	fi
}

# 검사용 가짜 지역(때.zic)은 옛 바뀜까지 다 적은 파일과 끝줄의 규칙에 맡기는 파일, 두 가지로 만든다
zic=$(command -v zic || echo /usr/sbin/zic)
if [ -x "$zic" ]; then
	"$zic" -b slim -d "$dir/slim" 검사/때.zic
	"$zic" -b fat -d "$dir/fat" 검사/때.zic
else
	echo "시간대 검사: zic 가 없어 가짜 지역은 건너뛴다"
fi

while IFS='|' read -r tz sec want; do
	case $tz in
	@*)
		[ -x "$zic" ] || continue
		for kind in slim fat; do
			fixed "$(pwd)/$dir/$kind/${tz#@}" "$sec" "$want" "$kind ${tz#@}"
		done
		;;
	*) fixed "$tz" "$sec" "$want" "$tz" ;;
	esac
done < 검사/때고정.txt

# 시간대 파일이 아니거나 깨졌으면 세계 표준시로 친다. 죽지 않는다
: > "$dir/empty"
printf 'TZif2' > "$dir/short"
{ printf 'TZif2'; head -c 39 /dev/zero; } > "$dir/zeros"
{ printf 'TZif2'; head -c 15 /dev/zero; head -c 24 /dev/zero | tr '\0' '\377'; head -c 64 /dev/zero; } > "$dir/huge"
{ printf 'TZif'; head -c 200 /dev/zero; } > "$dir/version1"
printf 'seoul\n' > "$dir/text"
if [ -x "$zic" ]; then
	head -c 70 "$dir/fat/Test/North" > "$dir/cut1"
	head -c 700 "$dir/fat/Test/North" > "$dir/cut2"
else
	cp "$dir/short" "$dir/cut1"
	cp "$dir/short" "$dir/cut2"
fi
long=$(head -c 5000 /dev/zero | tr '\0' a)
for f in empty short zeros huge version1 text cut1 cut2; do
	fixed "$(pwd)/$dir/$f" 1814443200 "2027-07-01 12:00:00" "$f"
done
fixed Asia 1814443200 "2027-07-01 12:00:00" "폴더"
fixed "$long" 1814443200 "2027-07-01 12:00:00" "아주 긴 이름"
fixed "/$long" 1814443200 "2027-07-01 12:00:00" "아주 긴 길"

if [ "$bad" -ne 0 ]; then
	echo "시간대 검사: $n 가지 가운데 $bad 가지가 다르다"
	exit 1
fi
echo "시간대 $n가지 통과"
