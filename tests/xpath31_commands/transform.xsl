<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
<xsl:param name="p" select="'none'"/>
<xsl:template match="/"><r p="{$p}" base="{tokenize(static-base-uri(), '/')[last()]}"><xsl:value-of select="count(//*)"/></r><xsl:message>not printed</xsl:message></xsl:template>
<xsl:template name="wrong"><xsl:sequence select="1 div 0"/></xsl:template>
</xsl:stylesheet>
