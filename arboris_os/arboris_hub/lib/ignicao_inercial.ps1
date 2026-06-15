# Exemplo de loop de forja autônoma
while($true) {
    if ((Get-Date).Hour -eq 3) { # Audit noturna
        ./hermes_hub_audit.ps1
    }
    ./deploy_autonomo.ps1
    Start-Sleep -Seconds 300
}