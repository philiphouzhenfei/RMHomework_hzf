# README
这是一行新建文件的尝试
我在作业里遇到的第一个问题是不会用cmake，但是求助ai还是很快的
不过最大的问题是无法git push origin main。首先是最传统的https模式，一直提示：
{“philip@philip-ThinkBook-16p-G6-IAX:~/文档/MyLinuxCode/RMHomework_hzf/0_CMake/Tas
k_0/build$ git push origin main
fatal: 无法访问 'https://github.com/philiphouzhenfei/RMHomework_hzf.git/'：server certificate verification failed. CAfile: none CRLfile: none”}
更新ca证书没有用，最后ai根据提示.
{“philip@philip-ThinkBook-16p-G6-IAX:~/文档/MyLinuxCode/RMHomework_hzf/0_CMake/Tas
k_0/build$ curl -v https://github.com/philiphouzhenfei/RMHomework_hzf.git
* Host github.com:443 was resolved.
* IPv6: (none)
* IPv4: 127.0.0.1
*   Trying 127.0.0.1:443...
* Connected to github.com (127.0.0.1) port 443
* ALPN: curl offers h2,http/1.1
* TLSv1.3 (OUT), TLS handshake, Client hello (1):
*  CAfile: /etc/ssl/certs/ca-certificates.crt
*  CApath: /etc/ssl/certs
* TLSv1.3 (IN), TLS handshake, Server hello (2):
* TLSv1.3 (IN), TLS handshake, Encrypted Extensions (8):
* TLSv1.3 (IN), TLS handshake, Certificate (11):
* TLSv1.3 (OUT), TLS alert, unknown CA (560):
* SSL certificate problem: unable to get local issuer certificate
* Closing connection
curl: (60) SSL certificate problem: unable to get local issuer certificate
More details here: https://curl.se/docs/sslcerts.html

curl failed to verify the legitimacy of the server and therefore could not
establish a secure connection to it. To learn more about this situation and
how to fix it, please visit the web page mentioned above.“}
判定是被dns污染了，于是推荐我使用ssh协议。而我的好高中同学早就跟我说他不使用https而是用ssh-key。于是我转而使用ssh。在生成完密钥之后，发现：{philip@philip-ThinkBook-16p-G6-IAX:~/文档/MyLinuxCode/RMHomework_hzf/0_CMake/Task_0/build$ ssh -T git@github.com
ssh: connect to host github.com port 22: Connection refused}
md傻逼校园网把我22端口屏蔽了，于是只能切换到443端口。终于能成功提交了。
