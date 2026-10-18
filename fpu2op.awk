# Rewrites a 68080 asm file for the V2 cores (Apollo boards 1, 2, 6), which lack the three-operand FPU forms:
#   op a,b,c  ->  fmove b,c + op a,c   (or just op a,c when b is c)
# and suffixes every public symbol with V2 so both copies link into one library. Used by the Makefile's v2/ rule.
# Assumes no instruction writes its first source (op a,b,a), which would need a temporary; it fails the build if one appears.

function trim(s) { gsub(/^[ \t]+|[ \t]+$/, "", s); return s }

# Splits operands on commas outside parentheses.
function splitOps(s, out,    n, depth, cur, i, ch)
{
	n = 0; depth = 0; cur = ""
	for(i = 1; i <= length(s); ++i)
	{
		ch = substr(s, i, 1)
		if(ch == "(") depth++
		if(ch == ")") depth--
		if(ch == "," && depth == 0) { out[++n] = trim(cur); cur = ""; continue }
		cur = cur ch
	}
	out[++n] = trim(cur)
	return n
}

FNR == 1 {
	delete pub
	while((getline line < FILENAME) > 0)
		if(match(line, /^[ \t]+public[ \t]+_[A-Za-z0-9_]+/))
		{
			sym = line; sub(/^[ \t]+public[ \t]+/, "", sym); sub(/[ \t;].*$/, "", sym)
			pub[sym] = 1
		}
	close(FILENAME)
}

{
	line = $0
	for(sym in pub)
	{
		out = ""; rest = line
		while(match(rest, sym))
		{
			before = substr(rest, RSTART - 1, 1); after = substr(rest, RSTART + RLENGTH, 1)
			out = out substr(rest, 1, RSTART + RLENGTH - 1)
			if((RSTART == 1 || before !~ /[A-Za-z0-9_]/) && after !~ /[A-Za-z0-9_]/)
				out = out "V2"
			rest = substr(rest, RSTART + RLENGTH)
		}
		line = out rest
	}
	sub(/include[ \t]+"raster\/edge_walk.inc"/, "include \"v2/raster/edge_walk.inc\"", line)

	code = line; comment = ""
	if((p = index(code, ";")) > 0) { comment = substr(code, p); code = substr(code, 1, p - 1) }

	if(match(code, /^[ \t]+f[a-z]+(\.[bwlsdxp])?[ \t]+/))
	{
		head = substr(code, 1, RLENGTH); mnem = trim(head)
		n = splitOps(substr(code, RLENGTH + 1), ops)
		if(n == 3)
		{
			if(ops[3] == ops[1] && ops[3] != ops[2])
			{
				printf("%s:%d: %s writes its first source\n", FILENAME, FNR, $0) > "/dev/stderr"
				exit 1
			}
			if(ops[2] != ops[3])
				print "\tfmove\t" ops[2] "," ops[3]
			print "\t" mnem "\t" ops[1] "," ops[3] "\t\t\t" comment
			next
		}
	}
	print line
}
