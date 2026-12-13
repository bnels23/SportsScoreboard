const {spawnSync}=require('node:child_process')
const path=require('node:path')
const root=path.resolve(__dirname,'..')
const result=spawnSync(process.execPath,[path.join(__dirname,'portal_browser.cjs')],{
 cwd:root,stdio:'inherit',env:process.env
})
if(result.error)throw result.error
process.exit(result.status===null?1:result.status)
