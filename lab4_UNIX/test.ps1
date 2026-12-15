$ErrorActionPreference = 'Stop'
$api = 'http://127.0.0.1:8080/primes'
function Test-PrimeRange($query, $expected) {
    $result = Invoke-RestMethod "${api}?$query"
    if ($result.count -ne $expected) { throw "Wrong count for $query" }
    $sum = ($result.workers.PSObject.Properties.Value | Measure-Object -Sum).Sum
    if ($sum -ne $result.tasks) { throw "Wrong task distribution for $query" }
    $result
}

$small = Test-PrimeRange 'from=0&to=30' 10
if (($small.primes -join ',') -ne '2,3,5,7,11,13,17,19,23,29') { throw 'Wrong list' }
$null = Test-PrimeRange 'from=0&to=1' 0
$null = Test-PrimeRange 'from=2&to=2' 1
$null = Test-PrimeRange 'from=49&to=49' 0
$multi = Test-PrimeRange 'from=1&to=100000' 9592
if ($multi.primes.Length -ne 9592 -or $multi.primes[-1] -ne 99991) { throw 'Wrong merged list' }
for ($i = 1; $i -lt $multi.primes.Length; $i++) {
    if ($multi.primes[$i] -le $multi.primes[$i-1]) { throw 'Wrong order' }
}
foreach ($query in 'from=10&to=5','to=-1','to=abc','to=100000001','to=100001&list=1') {
    try {
        $null = Invoke-RestMethod "${api}?$query"
        throw "Accepted invalid query $query"
    } catch {
        if ($_.Exception.Response.StatusCode -ne 400) { throw }
    }
}
$large = Test-PrimeRange 'from=1&to=10000000' 664579
if ($large.tasks -ne 1000 -or $null -ne $large.primes) { throw 'Wrong large response' }
$large | ConvertTo-Json
'Tests passed'
