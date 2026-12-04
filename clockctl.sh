#!/bin/bash
# Usage: clockctl.sh HOST
# Shows the clock's settings menu over the network, the same menu as on the USB
# serial port. Changes go to the clock with "Save and reboot".
#
# The clock must have a config secret (menu entry "Config secret"). The script
# reads it from the environment variable CLOCK_SECRET, or asks for it.
# Needs bash, nc and openssl. Works on macOS and Linux.
set -u

port=7023
host=${1:-}
if [ -z "$host" ]; then
	echo "Usage: $0 HOST" >&2
	exit 2
fi
secret=${CLOCK_SECRET:-}
if [ -z "$secret" ]; then
	read -rsp "Config secret: " secret
	echo
fi

# Sends one signed request: request COMMAND [KEY=VALUE ...]. Prints the answer.
request() {
	local nonce payload mac kv
	nonce=$(printf 'nonce' | nc -u -w 1 "$host" "$port" | sed -n 's/^nonce //p')
	if [ -z "$nonce" ]; then
		echo "error: no answer from $host"
		return
	fi
	payload="$nonce"$'\n'"$1"
	shift
	for kv in "$@"; do
		payload="$payload"$'\n'"$kv"
	done
	mac=$(printf '%s' "$payload" | openssl dgst -sha256 -hmac "$secret" | awk '{print $NF}')
	printf '%s\n%s' "$mac" "$payload" | nc -u -w 1 "$host" "$port"
}

# The settings, one line each: key, label, type and value, separated by tabs.
answer=$(request get)
case $answer in
error*|"")
	echo "${answer:-error: no answer from $host}" >&2
	exit 1
	;;
esac
keys=() labels=() types=() values=() changed=()
while IFS=$'\t' read -r key label type value; do
	keys+=("$key")
	labels+=("$label")
	types+=("$type")
	values+=("$value")
	changed+=(0)
done <<<"$answer"

count=${#keys[@]}
item_save=$count
items=$((count + 2))
selected=0
message=""

# The menu draws on the terminal's alternate screen, so it leaves nothing in the
# scrollback. The closing text shows on the normal screen.
closing=""
trap 'printf "\033[0m\033[?1049l"; if [ -n "$closing" ]; then printf "%s\n" "$closing"; fi' EXIT
printf '\033[?1049h'

show_value() {
	local i=$1
	if [ "${types[i]}" = secret ]; then
		if [ -z "${values[i]}" ]; then
			printf '(not set)'
		else
			printf '********'
		fi
	elif [ -z "${values[i]}" ] && [ "${types[i]}" = address ] && dhcp_on; then
		printf '(none yet)'
	elif [ -z "${values[i]}" ]; then
		printf '(not set)'
	elif [ "${types[i]#number:}" != "${types[i]}" ]; then
		printf '%s%s' "${values[i]}" "${types[i]#number:}"
	else
		printf '%s' "${values[i]}"
	fi
}

render() {
	printf '\033[2J\033[H'
	printf 'Pico HDMI clock - configuration (%s)\r\n' "$host"
	printf '===============================\r\n\r\n'
	local i
	for ((i = 0; i < items; i++)); do
		if [ "$i" -eq "$selected" ]; then
			printf '\033[7m> '
		else
			printf '  '
		fi
		if [ "$i" -lt "$count" ]; then
			printf '%-18s' "${labels[i]}"
			show_value "$i"
		elif [ "$i" -eq "$item_save" ]; then
			printf 'Save and reboot'
		else
			printf 'Quit without saving'
		fi
		printf '\033[0m\r\n'
	done
	printf '\r\n%s\r\n\r\n' "$message"
	printf 'Up/Down: move   Enter: edit or select   q: quit\r\n'
}

# True while the dhcp setting is on. The address settings are then read only.
dhcp_on() {
	local k
	for ((k = 0; k < count; k++)); do
		[ "${keys[k]}" = dhcp ] && [ "${values[k]}" = on ] && return 0
	done
	return 1
}

# Picks the next choice of a choice setting.
next_choice() {
	local i=$1 list choice first="" take=0
	list=${types[i]#choice:}
	IFS=, read -ra choices <<<"$list"
	for choice in "${choices[@]}"; do
		[ -z "$first" ] && first=$choice
		if [ "$take" -eq 1 ]; then
			values[i]=$choice
			return
		fi
		[ "$choice" = "${values[i]}" ] && take=1
	done
	values[i]=$first
}

edit() {
	local i=$1 new k
	if [ "${types[i]}" = address ] && dhcp_on; then
		message='Set by DHCP. Switch DHCP off to change it.'
		return
	fi
	case ${types[i]} in
	switch)
		if [ "${values[i]}" = on ]; then values[i]=off; else values[i]=on; fi
		if [ "${keys[i]}" = dhcp ] && [ "${values[i]}" = off ]; then
			# The addresses in use become the fixed addresses.
			for ((k = 0; k < count; k++)); do
				[ "${types[k]}" = address ] && changed[k]=1
			done
		fi
		;;
	choice:*)
		next_choice "$i"
		;;
	secret)
		printf '\r\nNew %s (Enter alone keeps the old one): ' "${labels[i]}"
		read -rs new
		[ -z "$new" ] && return
		values[i]=$new
		;;
	*)
		printf '\r\nNew %s (Enter alone keeps "%s"): ' "${labels[i]}" "${values[i]}"
		read -r new
		[ -z "$new" ] && return
		values[i]=$new
		;;
	esac
	changed[i]=1
	message='Changed. Choose "Save and reboot" to keep it.'
}

save() {
	local i args=()
	for ((i = 0; i < count; i++)); do
		[ "${changed[i]}" -eq 1 ] && args+=("${keys[i]}=${values[i]}")
	done
	if [ "${#args[@]}" -eq 0 ]; then
		message="Nothing changed."
		return 1
	fi
	message=$(request set "${args[@]}")
	case $message in
	Saved*) return 0 ;;
	esac
	return 1
}

while true; do
	render
	IFS= read -rsn1 key
	case $key in
	$'\033')
		# An arrow key sends ESC [ A or ESC [ B. A lone Esc quits.
		rest=""
		IFS= read -rsn2 -t 1 rest
		case $rest in
		'[A' | OA) key=k ;;
		'[B' | OB) key=j ;;
		*) key=q ;;
		esac
		;;
	esac
	case $key in
	k) selected=$(((selected + items - 1) % items)) message="" ;;
	j) selected=$(((selected + 1) % items)) message="" ;;
	q)
		closing="Menu closed. Nothing saved."
		exit 0
		;;
	"")
		if [ "$selected" -lt "$count" ]; then
			edit "$selected"
		elif [ "$selected" -eq "$item_save" ]; then
			if save; then
				closing=$message
				exit 0
			fi
		else
			closing="Menu closed. Nothing saved."
			exit 0
		fi
		;;
	esac
done
